/*
 * frank-nes — the NES-style pixel font: capitals, digits and some
 * punctuation, 7 pixels high with two-pixel strokes, each pixel drawn as a
 * scale x scale square. For the logo, headings and badges; running text is
 * Inter (font.h). Lower case is drawn as upper case.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdint.h>

#define PIX_H 7

/* Width of s at scale, in pixels (no trailing gap) */
int pix_width(const char *s, int scale);
/* s with its top at y; rows: PIX_H palette indices, one per glyph row (a
 * gradient down the letters), or NULL for c everywhere; shadow: a palette
 * index for a drop shadow scale pixels right and down, or -1. Returns the x
 * after the text. */
int pix_draw(int x, int y, const char *s, int scale, uint8_t c, const uint8_t *rows, int shadow);
/* Centred on cx */
void pix_draw_center(int cx, int y, const char *s, int scale, uint8_t c, const uint8_t *rows, int shadow);
