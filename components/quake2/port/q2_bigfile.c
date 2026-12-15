// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Where a map file goes while it loads.
//
// A level loads its .bsp file twice, whole: the server's collision model
// (qcommon/cmodel.c) and the renderer (ref_soft/r_model.c) each read it
// with FS_LoadFile(), take what they need and free it. The largest maps
// are 2.9 to 3.1 MB. ESP32_QUAKE2's FS_LoadFile() (qcommon/files.c) puts
// the file in the arena, and when the arena has no free piece that large,
// in the model hunk pool (other/q_hunk.c), best fit: at the bottom of the
// empty pool. The renderer then puts the world after it (Hunk_Begin(4 MB))
// and frees the file. That leaves a hole of 3 MB under the world, which
// the models (Hunk_Begin(1 MB) each) cut up, until no free 1 MB piece is
// left: "Hunk_Begin: hunk pool exhausted (1048576 needed, 45 blocks live)"
// on lab (the badge, build 7, 2026-12-14).
//
// So FS_LoadFile() is wrapped (-Wl,--wrap, CMakeLists.txt). A file of
// 1 MB or more goes to the top of the hunk pool: the pool is empty during
// both loads (Q_MapLoading() frees all models first), the world goes under
// the file, and the file leaves no hole when it goes. When it does not fit
// there, the arena, and then upstream's own way. The arena keeps no 3 MB
// pieces either, which cut it up as well. Smaller files go upstream's way.
//
// The mission packs have larger maps: rhangar1.bsp (Ground Zero) is 3.8 MB
// and xswamp.bsp (The Reckoning) 3.55 MB. The world of a map takes about
// as much hunk memory as its file (base1: 2.08 MB file, 2.17 MB world), so
// a 3.8 MB file and its world did not both fit in the 7.5 MB pool, and the
// world can be more than the renderer's fixed 4 MB as well. On xswamp the
// 4 MB was not free under the file: "Hunk_Begin: hunk pool exhausted
// (4194304 needed, 2 blocks live)" (the badge, 0.2.0 release build,
// 2026-12-15). The pool is now 8.5 MB (CMakeLists.txt), the arena is
// full while a pack map loads, and a map file stays at the top of the pool only when a
// world of WORLD_PER_FILE times the file still fits under it; otherwise
// it goes to the arena. And Hunk_Begin() is wrapped as well: the world's
// Hunk_Begin(4 MB) takes the largest free block instead, which Hunk_End()
// then cuts back to what the world used.
//
// The pool's blocks are q_hunk.c's (blocks[], numblocks): a block is taken
// here as Hunk_Begin() takes one, and FS_FreeFile() gives it back with
// Hunk_Free(), which finds it by its start. Game task only, as the rest
// of the file system.

#include "qcommon/qcommon.h"
#include "other/q_arena.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"

static char const TAG[] = "q2_bigfile";

#define BIG_FILE   (1024 * 1024)
#define FS_TAG_ARENA 0x4e4e5253  // as qcommon/files.c
#define FS_TAG_HUNK  0x544e5253

// As other/q_hunk.c.
#define HUNK_MAX_BLOCKS 1024
typedef struct {
    unsigned char* start;
    int            size;
    int            used;
} hunkblock_t;
extern hunkblock_t   blocks[];
extern int           numblocks;
extern unsigned char hunk_pool[];
void                 Hunk_Free(void* base);

// The size of the pool: q_hunk.c's HUNK_POOL_SIZE, from CMakeLists.txt.
#ifndef Q2_HUNK_POOL_SIZE
#error "Q2_HUNK_POOL_SIZE is not set"
#endif

// Takes `size` bytes from the end of the free block with the highest
// address that has room. NULL when there is none.
static unsigned char* hunk_take_top(int size) {
    size = (size + 63) & ~63;  // blocks start on 32 bytes at least, as Hunk_End() leaves them
    if (numblocks == 0) {
        // As Hunk_Begin() on an empty pool.
        blocks[0].start = hunk_pool;
        blocks[0].size  = Q2_HUNK_POOL_SIZE;
        blocks[0].used  = 0;
        numblocks       = 1;
    }
    for (int i = numblocks - 1; i >= 0; i--) {
        if (blocks[i].used || blocks[i].size < size) {
            continue;
        }
        if (blocks[i].size == size) {
            blocks[i].used = 1;
            return blocks[i].start;
        }
        if (numblocks >= HUNK_MAX_BLOCKS) {
            return NULL;
        }
        // Split: the free rest stays block i, the file is block i + 1.
        memmove(&blocks[i + 2], &blocks[i + 1], (numblocks - i - 1) * sizeof(hunkblock_t));
        numblocks++;
        blocks[i].size -= size;
        blocks[i + 1].start = blocks[i].start + blocks[i].size;
        blocks[i + 1].size  = size;
        blocks[i + 1].used  = 1;
        return blocks[i + 1].start;
    }
    return NULL;
}

// The largest free block of the pool, in bytes.
static int hunk_largest_free(void) {
    if (numblocks == 0) {
        return Q2_HUNK_POOL_SIZE;
    }
    int largest = 0;
    for (int i = 0; i < numblocks; i++) {
        if (!blocks[i].used && blocks[i].size > largest) {
            largest = blocks[i].size;
        }
    }
    return largest;
}

// A world takes this much hunk memory per byte of its map file, with room
// to spare: 1.04 on base1 (see the top of the file).
#define WORLD_PER_FILE(len) ((len) + (len) / 10)
#define WORLD_HUNK          0x400000  // ref_soft/r_model.c, Mod_LoadBrushModel

void* __real_Hunk_Begin(int maxsize);

void* __wrap_Hunk_Begin(int maxsize) {
    if (maxsize == WORLD_HUNK) {
        const int largest = hunk_largest_free() & ~63;
        if (largest > maxsize) {
            maxsize = largest;
        }
    }
    return __real_Hunk_Begin(maxsize);
}

static bool is_map(const char* path) {
    const size_t n = strlen(path);
    return n > 4 && strcmp(path + n - 4, ".bsp") == 0;
}

int __real_FS_LoadFile(char* path, void** buffer);

int __wrap_FS_LoadFile(char* path, void** buffer) {
    if (buffer == NULL) {
        return __real_FS_LoadFile(path, buffer);
    }
    FILE*     h   = NULL;
    const int len = FS_FOpenFile(path, &h);
    if (h == NULL) {
        *buffer = NULL;
        return -1;
    }
    if (len < BIG_FILE) {
        fclose(h);
        return __real_FS_LoadFile(path, buffer);
    }

    unsigned int   tag = FS_TAG_HUNK;
    unsigned char* b   = hunk_take_top(len + 8);
    if (b != NULL && is_map(path) && hunk_largest_free() < WORLD_PER_FILE(len)) {
        Hunk_Free(b);  // no room for the world under it
        b = NULL;
    }
    if (b == NULL) {
        tag = FS_TAG_ARENA;
        b   = Q_Arena_Alloc(len + 8);
    }
    if (b == NULL) {
        fclose(h);
        ESP_LOGW(TAG, "%s (%d bytes): no room at the top of the hunk pool or in the arena", path, len);
        return __real_FS_LoadFile(path, buffer);
    }
    *(unsigned int*)b = tag;
    Com_Printf("FS_BIG: %s (%d bytes) in the %s\n", path, len, tag == FS_TAG_HUNK ? "hunk pool" : "arena");
    FS_Read(b + 8, len, h);
    fclose(h);
    *buffer = b + 8;
    return len;
}
