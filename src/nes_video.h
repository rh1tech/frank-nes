/*
 * frank-nes — the screen: the game's 256x240 frame in the middle of
 * frank-sdk's 320x240 mode (shown 2x2 at 640x480@60), or the menus' own
 * 640x480 in 256 colours.
 *
 * One arena of 640x480 bytes in SRAM holds QuickNES's frame buffers while a
 * game runs and the menus' frame buffer while they are shown.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "app/settings.h"   /* CRT_* */

#define NES_W 256
#define NES_H 240
/* the palette entry the side bars and cropped lines use: kept black, and
 * outside the range QuickNES is given (nes_video_palette_end) */
#define NES_VIDEO_BLACK 255
#define UI_W 640
#define UI_H 480

/* UI_W x UI_H bytes: the menus' frame buffer, or QuickNES's pixels */
uint8_t *nes_video_arena(void);
/* The menus' 640x480 (true) or the game (false), from the next vertical
 * blank, through a black palette; returns once it is shown (still black:
 * the menus fade themselves in). false: the output has no 640x480 mode. */
bool nes_video_set_ui(bool on);
bool nes_video_ui(void);
/* The menus' palette: 256 RGB triplets, from the next vertical blank */
void nes_video_set_ui_palette(const uint8_t (*rgb)[3]);

/* frank_video_init, the row and vsync callbacks */
void nes_video_init(void);
/* core 1 on the output */
void nes_video_start(void);
/* QuickNES's host palette: 0..this-1 */
int nes_video_palette_end(void);
/* A finished frame (pitch bytes a row) and its palette (count entries, RGB):
 * both shown from the next vertical blank. The frame must stay untouched
 * until the vblank after the next post. */
void nes_video_post(const uint8_t *pixels, long pitch, const uint8_t (*rgb)[3], int count);
/* The CRT look (CRT_*, scanline strength 0..10): from the next
 * nes_video_set_ui(false) for the mode, the next frame for the colours */
void nes_video_set_crt(int mode, int strength);
/* Overscan cut on every side, in NES pixels (0, 8 or 16) */
void nes_video_set_crop(int px);
/* Blank the game picture (black, palette left alone) */
void nes_video_blank(void);
/* Until the next vertical blank */
void nes_video_wait_vblank(void);
uint32_t nes_video_frames(void);
