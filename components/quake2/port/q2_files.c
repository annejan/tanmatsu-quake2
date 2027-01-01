// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Keeps the PAK files open. The engine opens a PAK again for every file it
// reads from it, and closes it after (FS_FOpenFile() in qcommon/files.c).
// On the badge's FAT card each open of the 184 MB pak0.pak costs about
// 60 ms: FatFs follows the file's cluster chain to build its fast-seek
// table, or to seek without one. A level reads hundreds of files, and the
// first one took over 30 s (build 1, 2026-12-14).
//
// So fopen() and fclose() are wrapped (-Wl,--wrap, components/quake2/
// CMakeLists.txt). A PAK opened for reading comes from a pool of open
// handles, and its fclose() puts it back. The engine seeks to the file it
// wants right after the open, so a handle from the pool needs nothing else.
// Every other file goes to the real fopen() and fclose().
//
// Each open also counts as progress for the stall detector (tpk_crashlog): a
// level that loads draws no frames for a while.
//
// Only the game task opens PAK files, so the pool has no lock.

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "esp_log.h"

#include "tpk_crashlog.h"

static const char TAG[] = "q2_files";

FILE* __real_fopen(const char* path, const char* mode);
int   __real_fclose(FILE* file);

// pak0.pak to pak2.pak, a mission pack's own, and the handles the engine
// keeps open itself (one for each PAK, FS_LoadPackFile()): with room to
// spare for a PAK open twice at the same time.
#define POOL_SIZE 12
#define PATH_MAX_LEN 96

typedef struct {
    FILE* file;
    bool  in_use;
    char  path[PATH_MAX_LEN];
} pooled_t;

static pooled_t pool[POOL_SIZE];

static bool is_pak_read(const char* path, const char* mode) {
    if (mode == NULL || strcmp(mode, "rb") != 0) {
        return false;
    }
    const size_t len = strlen(path);
    return len > 4 && len < PATH_MAX_LEN && strcasecmp(path + len - 4, ".pak") == 0;
}

FILE* __wrap_fopen(const char* path, const char* mode) {
    tpk_crashlog_progress();
    if (!is_pak_read(path, mode)) {
        return __real_fopen(path, mode);
    }
    for (int i = 0; i < POOL_SIZE; i++) {
        if (pool[i].file != NULL && !pool[i].in_use && strcmp(pool[i].path, path) == 0) {
            pool[i].in_use = true;
            clearerr(pool[i].file);
            return pool[i].file;
        }
    }
    FILE* file = __real_fopen(path, mode);
    if (file == NULL) {
        return NULL;
    }
    for (int i = 0; i < POOL_SIZE; i++) {
        if (pool[i].file == NULL) {
            pool[i].file   = file;
            pool[i].in_use = true;
            strlcpy(pool[i].path, path, sizeof(pool[i].path));
            ESP_LOGI(TAG, "%s: handle %d kept open", path, i);
            return file;
        }
    }
    ESP_LOGW(TAG, "%s: pool full, an ordinary handle", path);
    return file;
}

int __wrap_fclose(FILE* file) {
    for (int i = 0; i < POOL_SIZE; i++) {
        if (pool[i].file == file && file != NULL) {
            pool[i].in_use = false;
            return 0;
        }
    }
    return __real_fclose(file);
}
