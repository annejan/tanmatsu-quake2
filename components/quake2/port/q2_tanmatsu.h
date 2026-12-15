// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Quake II on the Tanmatsu: how the application starts the game and how the
// game gets back to the launcher.

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Where the SD card is mounted, and the game's folder on it. The folder is
// Quake II's base folder: baseq2/ (pak0.pak, pak1.pak, pak2.pak) is in it,
// and music/ with the CD tracks. The player sees the folder as /quake2 on
// the card.
#define Q_SD_MOUNT "/sd"
#define Q_FOLDER   "/quake2"
#define Q_DATA_DIR Q_SD_MOUNT Q_FOLDER

// The picture the engine draws (port_esp32.c in the engine sets it):
// 320x240, which the PPA scales by 2 to 640x480 in the middle of the panel.
#define Q_WIDTH  320
#define Q_HEIGHT 240

// Starts the game on a task of its own and returns at once. The display, the
// audio codec and the SD card must be up, and the card mounted at
// Q_SD_MOUNT.
// `game` is the folder of a mission pack ("xatrix", "rogue"), or NULL for
// Quake II itself.
// `show_error` shows a text on the panel and waits until the player has
// read it. Sys_Error() calls it when the game has to stop.
void q_tanmatsu_start(const char* game, void (*show_error)(const char* message));

#ifndef Q_RELEASE
// An unattended run (main.c, Q_DATA_DIR "/autorun.txt"), set before
// q_tanmatsu_start(): `args` are more words for the engine's command line
// ("+map base1"), and after `seconds` of play the game leaves as by the
// power button. The console gets "AUTORUN done" when the log is on the card.
void q_tanmatsu_autorun(const char* args, unsigned seconds);
#endif

// Goes back to the launcher at once. Does not return.
void q_tanmatsu_quit(void) __attribute__((noreturn));

// The power button. The first call asks the game to stop, so that it writes
// config.cfg. A second call goes back to the launcher at once, and so does
// a game that has not stopped after five seconds. Any task may call this.
void q_tanmatsu_leave(void);

// The game stops with this message (Sys_Error()): shows it on the panel,
// then goes back to the launcher. Does not return.
void q_tanmatsu_fatal(const char* message) __attribute__((noreturn));

// The game is on its way out (Sys_Quit()): the power button's five seconds
// no longer count.
void q_tanmatsu_set_exiting(void);

// Sets up the colour table and the pictures for the panel (q2_vid.c). From
// the game task, before the engine starts.
void q_vid_init(void);

// The frame rate in a corner of the picture, on or off (Fn+F).
void q_vid_toggle_fps(void);

// Stop taking the badge's input events, so that somebody else can read
// them (the error screen).
void q_input_stop(void);

// Stop the sound output (q2_snd.c).
void q_snd_stop(void);

// A line in the log about the sound (q2_snd.c), for the heartbeat.
void q_snd_log(void);

// What the engine's arena holds, for the heartbeat; game task only.
int q_snd_cache_bytes(void);
int q_image_bytes(void);
int q_surfcache_bytes(void);
void q_zone_bytes(int* engine, int* game, int* level, int* other, int* big);

#ifdef __cplusplus
}
#endif
