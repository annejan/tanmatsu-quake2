// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// p4_memcpy() for the engine (ESP32_QUAKE2 calls it in 11 places), as the
// C library's memcpy().
//
// ESP32_QUAKE2 has its own components/p4_memcpy, a copy with the P4's
// vector instructions, from code that has no licence (mem_cpy_p4.hpp,
// "Copyright 2025 BitsForPeople", and its source repository
// ctag-fh-kiel/esp32p4_memcpy_pie_benchmark). That one is not built here.
// The calls are in model and picture loading, the console, the HUD's
// pictures and once a frame for a few KB: not where the frame time goes.

#pragma once

#include <string.h>

static inline void p4_memcpy(void* dst, const void* src, size_t n) {
    memcpy(dst, src, n);
}
