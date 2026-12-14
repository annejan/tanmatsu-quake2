// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// randk(), frandk(), crandk() and randk_seed() for a mission pack's game
// code, in place of Yamagi Quake II's shared/rand.c. That one is Marsaglia's
// KISS with a table of 0x200000 64-bit numbers: 16 MB, more than the badge
// has to spare. This is xorshift64* (Vigna), with 8 bytes of state. The game
// uses these for monster choices and effects, not for anything that needs a
// good generator. Built into each pack, where its names are hidden
// (q2_game_pack.cmake).

#include <stdint.h>

static uint64_t state = 0x9E3779B97F4A7C15ULL;

static uint64_t next(void) {
    uint64_t x = state;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    state = x;
    return x * 0x2545F4914F6CDD1DULL;
}

// A pseudorandom integer of 0 or more, as in shared/rand.c.
int randk(void) {
    return (int)(next() >> 33);
}

// From 0 to 1.
float frandk(void) {
    return (randk() & 32767) * (1.0 / 32767);
}

// From -1 to 1.
float crandk(void) {
    return (randk() & 32767) * (2.0 / 32767) - 1;
}

// shared/rand.c starts from the same state every time too.
void randk_seed(void) {
    state = 0x9E3779B97F4A7C15ULL;
    for (int i = 0; i < 16; i++) {
        next();
    }
}
