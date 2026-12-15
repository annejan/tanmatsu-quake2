// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What the renderer has in the engine's arena: the pictures and textures,
// and the surface cache. For the heartbeat of debug builds; only the game
// task may call these (they walk the renderer's tables).

#include "ref_soft/r_local.h"

#include "q2_tanmatsu.h"

extern image_t r_images[];
extern int     numr_images;
extern int     sc_size;

int q_image_bytes(void) {
    int bytes = 0;
    for (int i = 0; i < numr_images; i++) {
        const image_t* image = &r_images[i];
        if (image->registration_sequence == 0 || image->pixels[0] == NULL) {
            continue;
        }
        const int pixels = image->width * image->height;
        // A wall texture has its 4 mip levels in one block (r_image.c).
        bytes += image->type == it_wall ? pixels * (256 + 64 + 16 + 4) / 256 : pixels;
    }
    return bytes;
}

int q_surfcache_bytes(void) {
    return sc_size;
}

// The zone (qcommon/common.c) by tag: 0 is the engine's own (sounds,
// cvars, strings), 765 the game code's (TAG_GAME), 766 the level's
// (TAG_LEVEL). Also how much of it is in blocks of 64 KB or more.
typedef struct zhead_s {
    struct zhead_s *prev, *next;
    short           magic;
    short           tag;
    int             size;
} zhead_t;
extern zhead_t z_chain;

void q_zone_bytes(int* engine, int* game, int* level, int* other, int* big) {
    *engine = *game = *level = *other = *big = 0;
    for (const zhead_t* z = z_chain.next; z != &z_chain; z = z->next) {
        if (z->tag == 0) {
            *engine += z->size;
        } else if (z->tag == 765) {
            *game += z->size;
        } else if (z->tag == 766) {
            *level += z->size;
        } else {
            *other += z->size;
        }
        if (z->size >= 64 * 1024) {
            *big += z->size;
        }
    }
}
