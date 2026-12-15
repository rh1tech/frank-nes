/*
 * frank-nes — the NES pad, drawn: a shaded picture made of shapes (signed
 * distances), lit from the top left, in the art entries of the palette
 * (seven materials of 16 levels). The turbo buttons sit above B and A.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdint.h>

#define PADART_W 372
#define PADART_H 170

/* the materials into the palette's art entries (pal_master) */
void padart_palette(void);
/* the pad into buf (PADART_W x PADART_H indices), only the rectangle x, y,
 * w, h of it: lit, the MAP_* bits pressed (gold) */
void padart_render(uint8_t *buf, uint32_t lit, int x, int y, int w, int h);
/* how much the glow of button sel (a MAP_*) covers pad pixel px, py, at
 * breath k (0..1): 1 on its yellow line round the button, falling off in a
 * halo outwards, 0 elsewhere */
float padart_glow_alpha(int sel, int px, int py, float k);
/* the rectangle a MAP_* button takes, its glow included */
void padart_rect(int target, int *x, int *y, int *w, int *h);
/* the labels (SELECT START, B, A, TURBO): flat, drawn over the picture at
 * ox, oy on the current gfx target */
void padart_labels(int ox, int oy);
