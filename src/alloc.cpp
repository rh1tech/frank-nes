/*
 * frank-nes — C++ allocations in SRAM first.
 *
 * frank-sdk's malloc puts blocks over 14 KB in PSRAM; QuickNES's own objects
 * (the core, the PPU with its sprite and tile state) are read on every
 * instruction and pixel, so they go to SRAM while it lasts. The ROM and the
 * tile cache are PSRAM on purpose and are not allocated through here.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdlib.h>
#include <new>

#include "frank/platform.h"

static void *alloc(size_t n) {
    void *p = frank_sram_malloc(n);
    return p ? p : malloc(n);
}

void *operator new(size_t n) { return alloc(n); }
void *operator new[](size_t n) { return alloc(n); }
void *operator new(size_t n, const std::nothrow_t &) noexcept { return alloc(n); }
void *operator new[](size_t n, const std::nothrow_t &) noexcept { return alloc(n); }
void operator delete(void *p) noexcept { free(p); }
void operator delete[](void *p) noexcept { free(p); }
void operator delete(void *p, size_t) noexcept { free(p); }
void operator delete[](void *p, size_t) noexcept { free(p); }
