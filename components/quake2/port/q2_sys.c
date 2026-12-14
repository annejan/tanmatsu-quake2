// SPDX-FileCopyrightText: 1997-2001 Id Software, Inc.
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The parts of the engine's other/q_system.c that do not fit the badge,
// taken over with -Wl,--wrap (components/quake2/CMakeLists.txt):
//  - Sys_Error() and Sys_Quit() end the program with _Exit(), which on the
//    badge is a reset into the same app. Here they go back to the launcher,
//    Sys_Error() after showing its message;
//  - Sys_FindFirst() and the rest find nothing there. The engine uses them
//    for the save games (copying a slot's level files) and the list of
//    mods. Here they read the folder, as the Unix port of Quake II does
//    (linux/q_shlinux.c).

#include "qcommon/qcommon.h"
#include "other/glob.h"

#include "q2_tanmatsu.h"

#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "esp_log.h"

static const char TAG[] = "q2_sys";

void CL_Shutdown(void);

void __wrap_Sys_Error(char* error, ...) {
    static char text[1024];
    va_list     args;
    va_start(args, error);
    vsnprintf(text, sizeof(text), error, args);
    va_end(args);
    ESP_LOGE(TAG, "Sys_Error: %s", text);
    // As upstream: CL_Shutdown() writes config.cfg, once.
    CL_Shutdown();
    q_tanmatsu_fatal(text);
}

void __wrap_Sys_Quit(void) {
    q_tanmatsu_set_exiting();
    CL_Shutdown();
    Qcommon_Shutdown();
    q_tanmatsu_quit();
}

// Sys_FindFirst() and the rest: one search at a time, as in the engine.

static DIR* find_dir;
static char find_base[MAX_OSPATH];
static char find_pattern[MAX_OSPATH];
static char find_path[MAX_OSPATH + 256];  // find_base, a slash and a name

static bool attributes_match(const char* path, unsigned musthave, unsigned canthave) {
    struct stat st;
    if (stat(path, &st) != 0) {
        return false;
    }
    const bool dir = S_ISDIR(st.st_mode);
    if (dir && (canthave & SFF_SUBDIR)) {
        return false;
    }
    if ((musthave & SFF_SUBDIR) && !dir) {
        return false;
    }
    return true;
}

static char* find_next(unsigned musthave, unsigned canthave) {
    if (find_dir == NULL) {
        return NULL;
    }
    struct dirent* entry;
    while ((entry = readdir(find_dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        if (find_pattern[0] != '\0' && !glob_match(find_pattern, entry->d_name)) {
            continue;
        }
        snprintf(find_path, sizeof(find_path), "%s/%s", find_base, entry->d_name);
        if (attributes_match(find_path, musthave, canthave)) {
            return find_path;
        }
    }
    return NULL;
}

char* __wrap_Sys_FindFirst(char* path, unsigned musthave, unsigned canthave) {
    if (find_dir != NULL) {
        Sys_Error("Sys_BeginFind without close");
    }
    strlcpy(find_base, path, sizeof(find_base));
    char* slash = strrchr(find_base, '/');
    if (slash != NULL) {
        strlcpy(find_pattern, slash + 1, sizeof(find_pattern));
        *slash = '\0';
    } else {
        strlcpy(find_pattern, "*", sizeof(find_pattern));
    }
    if (strcmp(find_pattern, "*.*") == 0) {
        strlcpy(find_pattern, "*", sizeof(find_pattern));
    }
    find_dir = opendir(find_base);
    return find_next(musthave, canthave);
}

char* __wrap_Sys_FindNext(unsigned musthave, unsigned canthave) {
    return find_next(musthave, canthave);
}

void __wrap_Sys_FindClose(void) {
    if (find_dir != NULL) {
        closedir(find_dir);
    }
    find_dir = NULL;
}
