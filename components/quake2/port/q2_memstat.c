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
