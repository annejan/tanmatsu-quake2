// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// p4_memset() for the engine, as the C library's memset(): see
// p4_memcpy.h.

#pragma once

#include <string.h>

static inline void p4_memset(void* dst, int value, size_t n) {
    memset(dst, value, n);
}
