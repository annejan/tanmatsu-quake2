// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Quake II's CD player (client/cdaudio.h) for the Tanmatsu: the tracks are
// Ogg Vorbis files on the SD card, and port/cd_ogg.c plays them.
//
// The music folder is music/ in the game's folder (baseq2/music), or else
// music/ in Quake II's base folder, where the GOG release has its
// Track02.ogg to Track21.ogg. Track12 to Track21 are the tracks of the
// mission packs' CDs (file_track()). In the Options menu, "CD music" turns it on
// and off (the cd_nocd cvar); cd_volume (0 to 1) in the console sets how
// loud it plays.

#include "qcommon/qcommon.h"
#include "client/cdaudio.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "esp_log.h"
#include "esp_timer.h"

#include "cd_ogg.h"
#include "q2_tanmatsu.h"

static const char TAG[] = "q2_cd";

static bool    enabled;
static int     wanted_track;  // what the game asked for last; 0: none
static bool    wanted_loop;
static int     playing_track;  // 0: none
static int     last_volume = -1;
static cvar_t* cd_nocd;
static cvar_t* cd_volume;

// The mission pack whose CD tracks are in the shared music folder.
static enum { PACK_NONE, PACK_XATRIX, PACK_ROGUE } pack;

// The file for a CD track. The GOG release has the tracks of all three CDs
// in one folder: Track02 to Track11 are Quake II's, Track12 to Track21 are
// Ground Zero's tracks 2 to 11, and The Reckoning's CD had tracks of both.
// The table is the one of Yamagi Quake II (src/client/sound/ogg.c,
// getMappedGOGtrack()). Music in a pack's own music/ folder plays as it is.
static int file_track(int track) {
    static const int xatrix[12] = {0, 0, 9, 13, 14, 7, 16, 2, 15, 3, 4, 18};
    if (pack == PACK_ROGUE && track >= 2 && track <= 11) {
        return track + 10;
    }
    if (pack == PACK_XATRIX && track >= 2 && track <= 11) {
        return xatrix[track];
    }
    return track;
}

static bool folder_exists(const char* path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

int CDAudio_Init(void) {
    cd_nocd   = Cvar_Get("cd_nocd", "0", CVAR_ARCHIVE);
    cd_volume = Cvar_Get("cd_volume", "1", CVAR_ARCHIVE);
    // A new cvar counts as changed: CDAudio_Update() is for the changes
    // that come after.
    cd_nocd->modified = false;
    char path[MAX_OSPATH + 8];
    snprintf(path, sizeof(path), "%s/music", FS_Gamedir());
    pack = PACK_NONE;
    if (!folder_exists(path)) {
        snprintf(path, sizeof(path), "%s/music", Q_DATA_DIR);
        const char* dir   = FS_Gamedir();
        const char* slash = strrchr(dir, '/');
        const char* name  = slash != NULL ? slash + 1 : dir;
        if (strcasecmp(name, "xatrix") == 0) {
            pack = PACK_XATRIX;
        } else if (strcasecmp(name, "rogue") == 0) {
            pack = PACK_ROGUE;
        }
    }
    cd_ogg_set_folder(path);
    enabled = true;
    ESP_LOGI(TAG, "Music from %s", path);
    Com_Printf("CD music from %s\n", path);
    return 0;
}

static void play(int track, bool looping) {
    const int64_t         start  = esp_timer_get_time();
    const cd_ogg_result_t result = cd_ogg_play(file_track(track), looping);
    switch (result) {
        case CD_OGG_OK:
            playing_track = track;
            ESP_LOGI(TAG, "Track %d in %lld ms", track, (esp_timer_get_time() - start) / 1000);
            break;
        case CD_OGG_NO_FILE: playing_track = 0; break;  // track 1 is the data, and a track may be missing
        case CD_OGG_NO_MEMORY:
            playing_track = 0;
            Com_Printf("CD track %d: no memory for the music\n", track);
            break;
        default:
            playing_track = 0;
            Com_Printf("CD track %d does not play\n", track);
            break;
    }
}

void CDAudio_Play(int track, qboolean looping) {
    if (!enabled) {
        return;
    }
    wanted_track = track;
    wanted_loop  = looping;
    if (cd_nocd->value) {
        return;
    }
    if (track == playing_track && cd_ogg_playing()) {
        return;
    }
    if (track <= 0) {
        CDAudio_Stop();
        return;
    }
    play(track, looping);
}

void CDAudio_Stop(void) {
    if (enabled) {
        cd_ogg_stop();
        playing_track = 0;
    }
}

void CDAudio_Shutdown(void) {
    if (enabled) {
        cd_ogg_shutdown();
        enabled       = false;
        playing_track = 0;
    }
}

// The game window got or lost the focus: not on the badge.
void CDAudio_Activate(qboolean active) {
    (void)active;
}

// Once a frame: "CD music" on or off, and the volume.
void CDAudio_Update(void) {
    if (!enabled) {
        return;
    }
    if (cd_nocd->modified) {
        cd_nocd->modified = false;
        if (cd_nocd->value) {
            CDAudio_Stop();
        } else if (wanted_track > 0) {
            play(wanted_track, wanted_loop);
        }
    }
    int volume = (int)(cd_volume->value * 255.0f);
    if (volume < 0) {
        volume = 0;
    } else if (volume > 255) {
        volume = 255;
    }
    if (volume != last_volume) {
        cd_ogg_set_volume(volume);
        last_volume = volume;
    }
}
