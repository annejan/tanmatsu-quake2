// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A USB gamepad in Quake II. The buttons are Quake II's own names for a
// joystick with many buttons (JOY1 to JOY4, AUX1 to AUX11), so Options,
// Customize controls shows them and can change them. The sticks go into the
// player's move after the mouse. The shape is tanmatsu-quake's q_pad.c.

#include "client/client.h"

#include <stdbool.h>

#include "esp_log.h"

#include "autorun.h"
#include "q2_tanmatsu.h"
#include "usb_pad.h"

static const int game_keys[PAD_BUTTONS] = {
    [PAD_A] = K_JOY1,    [PAD_B] = K_JOY2,    [PAD_X] = K_JOY3,      [PAD_Y] = K_JOY4,
    [PAD_L1] = K_AUX1,   [PAD_R1] = K_AUX2,   [PAD_L2] = K_AUX3,     [PAD_R2] = K_AUX4,
    [PAD_L3] = K_AUX5,   [PAD_R3] = K_AUX6,   [PAD_UP] = K_AUX7,     [PAD_DOWN] = K_AUX8,
    [PAD_LEFT] = K_AUX9, [PAD_RIGHT] = K_AUX10, [PAD_BACK] = K_AUX11, [PAD_START] = K_ESCAPE,
};

static char* const commands[PAD_BUTTONS] = {
    [PAD_A]     = "+moveup",    // jump, and swim up
    [PAD_B]     = "+movedown",  // crouch, and swim down
    [PAD_X]     = "invuse",     // the chosen item
    [PAD_Y]     = "inven",
    [PAD_L1]    = "weapprev",
    [PAD_R1]    = "weapnext",
    [PAD_L2]    = "+moveup",
    [PAD_R2]    = "+attack",
    [PAD_L3]    = "+speed",     // for the arrow keys: a full stick runs already
    [PAD_R3]    = "centerview",
    [PAD_UP]    = "use Rocket Launcher",
    [PAD_DOWN]  = "use Super Shotgun",
    [PAD_LEFT]  = "invprev",
    [PAD_RIGHT] = "invnext",
    [PAD_BACK]  = "cmd help",   // the field computer, with the orders
};

// The name of the menu on the screen (q2_menu.c).
const char* M_Which(void);

// At full stick. The game lets nobody go faster (pm_maxspeed).
#define RUN 300.0f
// Degrees a second
#define YAW_SPEED   240.0f
#define PITCH_SPEED 150.0f

// An old config.cfg knows no pad, and "reset defaults" forgets it: when none
// of its buttons does anything, they get the commands above. So a player who
// changed or cleared some of them keeps that, and without a pad nothing is
// added to config.cfg.
static void bind_buttons(void) {
    for (int i = 0; i < PAD_BUTTONS; i++) {
        const char* now = keybindings[game_keys[i]];
        if (i != PAD_START && now != NULL && now[0] != '\0') {
            return;
        }
    }
    for (int i = 0; i < PAD_BUTTONS; i++) {
        if (commands[i] != NULL) {
            Key_SetBinding(game_keys[i], commands[i]);
        }
    }
}

void q_pad_frame(void (*key)(int key, bool down)) {
    const bool  menu     = cls.key_dest == key_menu;
    const char* which    = menu ? M_Which() : "";
    const bool  question = strcmp(which, "quit") == 0;
    const bool  grab     = strcmp(which, "keys grab") == 0;
    const bool  play     = cls.key_dest == key_game && !cl.attractloop;
    // Without a menu, on the title's demo and on the console, A opens the menu.
    const int menu_keys[PAD_BUTTONS] = {
        [PAD_A]    = question ? 'y' : menu ? K_ENTER : K_ESCAPE,
        [PAD_B]    = K_ESCAPE,
        [PAD_X]    = K_BACKSPACE,
        [PAD_BACK] = K_ESCAPE,
        [PAD_START] = K_ESCAPE,
        [PAD_UP]   = K_UPARROW,
        [PAD_DOWN] = K_DOWNARROW,
        [PAD_LEFT] = K_LEFTARROW,
        [PAD_RIGHT] = K_RIGHTARROW,
    };
    int keys[PAD_BUTTONS];
    memcpy(keys, play || grab ? game_keys : menu_keys, sizeof(keys));
    // STAT_LAYOUTS: 1 is the field computer, or the score between two levels; 2 is the inventory.
    const int shown = play && cls.state == ca_active && cl.frame.playerstate.pmove.pm_type != PM_FREEZE
                          ? cl.frame.playerstate.stats[STAT_LAYOUTS]
                          : 0;
    if (shown != 0) {
        keys[PAD_B] = K_ESCAPE;  // closes it
    }
    if (shown & 2) {
        // The cross goes through the list, and A uses what is chosen.
        keys[PAD_UP]   = game_keys[PAD_LEFT];
        keys[PAD_DOWN] = game_keys[PAD_RIGHT];
        keys[PAD_A]    = game_keys[PAD_X];
    }
    if (usb_pad_there()) {
        bind_buttons();
    }
    usb_pad_keys(keys, !play && !grab, key);
}

#ifndef Q_RELEASE
// Test builds say when the game starts or stops to fire, to jump and to
// crouch: the engine's two buttons with the keys that hold them, the move that
// went to the server last, and whether the player goes up.
static void log_game(void) {
    extern kbutton_t in_attack, in_up, in_down;
    extern void      usb_pad_log_early(void);
    usb_pad_log_early();
    static int       before;
    const usercmd_t* sent = &cl.cmds[(cls.netchan.outgoing_sequence - 1) & (CMD_BACKUP - 1)];
    const bool       up   = cl.frame.playerstate.pmove.velocity[2] > 100 * 8;
    const int now = (in_attack.state & 3) | (in_up.state & 1) << 2 | (in_down.state & 1) << 3 | (sent->buttons & BUTTON_ATTACK ? 16 : 0) |
                    (sent->upmove > 0 ? 32 : 0) | (sent->upmove < 0 ? 64 : 0) | (up ? 128 : 0);
    if (now != before) {
        ESP_LOGI("PAD", "game: +attack %d by %d %d, +moveup %d by %d %d, +movedown %d; sent: buttons %d, upmove %d%s", in_attack.state,
                 in_attack.down[0], in_attack.down[1], in_up.state, in_up.down[0], in_up.down[1], in_down.state, sent->buttons, sent->upmove,
                 up ? "; the player goes UP" : "");
        before = now;
    }
}
#endif

// The engine calls this for each move that it sends (-Wl,--wrap=IN_Move).
void __real_IN_Move(usercmd_t* cmd);
void __wrap_IN_Move(usercmd_t* cmd) {
    __real_IN_Move(cmd);
#ifndef Q_RELEASE
    log_game();
#endif
    float s[4];
    usb_pad_sticks(s);
    if (cls.key_dest != key_game) {
        return;
    }
    cmd->sidemove += s[0] * RUN;
    cmd->forwardmove -= s[1] * RUN;
    cl.viewangles[YAW] -= s[2] * YAW_SPEED * cls.frametime;
    // As "invert mouse" has it. CL_FinishMove() keeps it within 89 degrees.
    cl.viewangles[PITCH] += (m_pitch->value < 0 ? -s[3] : s[3]) * PITCH_SPEED * cls.frametime;
}

#ifndef Q_RELEASE
// What a test run needs to know (port/autorun.c)

const char* autorun_state(void) {
    static char state[80];
    char        map[32] = "-";
    if (cls.key_dest == key_menu) {
        snprintf(state, sizeof(state), "menu %s", M_Which());
        return state;
    }
    if (cl.attractloop) {
        return "demo";
    }
    if (cls.state != ca_active || cls.key_dest == key_console) {
        return "console";
    }
    if (cl.cinematictime > 0) {
        return "film";
    }
    if (!cl.refresh_prepped) {
        return "loading";
    }
    sscanf(cl.configstrings[CS_MODELS + 1], "maps/%31[^.]", map);
    const short* stats = cl.frame.playerstate.stats;
    const char*  kind  = cl.frame.playerstate.pmove.pm_type == PM_FREEZE ? "intermission" : stats[STAT_HEALTH] <= 0 ? "dead"
                         : stats[STAT_LAYOUTS] & 2                       ? "inventory"
                         : stats[STAT_LAYOUTS] & 1                       ? "computer"
                                                                         : "play";
    snprintf(state, sizeof(state), "%s %s", kind, map);
    return state;
}

void autorun_player(char* line, size_t size, float numbers[8]) {
    const player_state_t* ps = &cl.frame.playerstate;
    for (int i = 0; i < 3; i++) {
        numbers[i] = ps->pmove.origin[i] * 0.125f;
    }
    numbers[3] = ps->stats[STAT_HEALTH];
    numbers[4] = ps->stats[STAT_AMMO];  // not STAT_ARMOR: with a power armour it changes all the time
    numbers[5] = ps->gunindex;
    snprintf(line, size, "%s at %.0f %.0f %.0f, pitch %.0f yaw %.0f, health %d, ammo %d, item %d, %s", autorun_state(), (double)numbers[0],
             (double)numbers[1], (double)numbers[2], (double)ps->viewangles[PITCH], (double)ps->viewangles[YAW], ps->stats[STAT_HEALTH],
             ps->stats[STAT_AMMO], ps->stats[STAT_SELECTED_ITEM], ps->pmove.pm_flags & PMF_DUCKED ? "crouched" : "standing");
}

const uint16_t* autorun_picture(int* width, int* height) {
    *width  = Q_WIDTH;
    *height = Q_HEIGHT;
    return q_vid_picture();
}

void autorun_command(const char* command) {
    Cbuf_AddText((char*)command);
    Cbuf_AddText("\n");
}

void autorun_leave(void) {
    q_tanmatsu_leave();
}
#endif
