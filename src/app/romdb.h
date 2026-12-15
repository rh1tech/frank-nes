/*
 * frank-nes — what is known about a ROM: its CRC32 (of the data after the
 * 16-byte iNES header, as the metadata is keyed), its facts and box art
 * from /nes/metadata.bin (one file: an index by CRC, the texts, the covers
 * at the browser's size in their own palettes; tools/mkmeta.py makes it).
 *
 * CRCs are kept in PSRAM and in /nes/.crc (one "CRC SIZE PATH" line each),
 * so a ROM is read for it once.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "ui/art.h"

#define ROMDB_FILE "/nes/metadata.bin"

typedef struct {
    bool known;   /* the metadata has this game */
    char title[96];
    char year[8];
    char publisher[64];
    char genre[80];
    char players[12];
    char desc[1200];
} rom_info_t;

/* /nes/.crc and metadata.bin's index into memory */
void romdb_init(void);
/* The CRC of a ROM file; reads the file (and remembers it) when not known.
 * false: no such file */
bool romdb_crc(const char *path, uint32_t size, uint32_t *crc);
/* only if already known: no card access */
bool romdb_crc_known(const char *path, uint32_t size, uint32_t *crc);
/* The facts; false (info->known false) when the metadata has none */
bool romdb_info(uint32_t crc, rom_info_t *info);
/* The box art, as made for the browser's art box; false when there is none */
bool romdb_cover(uint32_t crc, art_t *art);
