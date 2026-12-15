/*
 * frank-nes — the menus' colours and palette layout: a dark page, the NES
 * console's greys, its red for what is chosen.
 *
 *   0..15    flat colours
 *   16..127  seven 16-step ramps for anti-aliased text and shapes, each from
 *            the colour it is drawn on to its own
 *   128..143 the header and footer ramp (bar -> white): never faded
 *   144..255 a picture (cover art): 112 colours
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdint.h>

#define C_BG        0
#define C_BAR       1
#define C_CARD      2
#define C_DIVIDER   3
#define C_RED       4
#define C_RED_DARK  5
#define C_WHITE     6
#define C_BLACK     7
#define C_GREY      8   /* the console's light grey */
#define C_GREY_MID  9
#define C_GREY_DARK 10  /* the console's dark band */
#define C_SEL       11  /* a chosen row */
#define C_GOLD      12
#define C_SEL_DIM   13  /* a chosen row when its list is not the one in use */
#define C_GOLD_DARK 14  /* the folder icon's outline */
#define C_SPARE1    15

#define RAMP_TEXT   16  /* page -> text */
#define RAMP_MUTED  32  /* page -> secondary text */
#define RAMP_ACCENT 48  /* page -> red */
#define RAMP_SHADOW 64  /* page -> black */
#define RAMP_CARD   80  /* page -> card */
#define RAMP_ONCARD 96  /* card -> text */
#define RAMP_ONSEL  112 /* chosen row -> white */
#define RAMP_CHROME 128 /* bar -> white */

#define ART_BASE    144
#define ART_COLORS  112

#define RGB_PAGE      0x16171BU
#define RGB_BAR       0x0E0F12U
#define RGB_CARD      0x24262CU
#define RGB_DIVIDER   0x30333BU
#define RGB_TEXT      0xF1F1F3U
#define RGB_MUTED     0x9A9DA6U
#define RGB_RED       0xE5252FU   /* the NES logo's red */
#define RGB_RED_DARK  0x7A1016U
#define RGB_GREY      0xC6C6CAU   /* the console's body */
#define RGB_GREY_MID  0x8E8F95U
#define RGB_GREY_DARK 0x45474DU   /* the console's dark band */
#define RGB_SEL       RGB_RED      /* the accent ramp draws the chosen row */
#define RGB_SEL_DIM   0x3A2226U
#define RGB_GOLD      0xF8B800U   /* NES palette $28 */
#define RGB_GOLD_DARK 0xA86A00U
#define RGB_SHADOW    0x000000U

/* The menus' palette into pal_master (the art entries left alone) */
void theme_load_palette(void);
