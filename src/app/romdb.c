/*
 * frank-nes — CRCs, facts and box art of ROMs (see romdb.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "romdb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ff.h"
#include "frank/platform.h"

#define CRC_FILE "/nes/.crc"
#define CRC_MAX 4096

typedef struct {
    uint32_t hash;   /* of the path */
    uint32_t size, crc;
} crc_ent_t;

static void meta_init(void);

static crc_ent_t *crcs;   /* PSRAM */
static int ncrc;

static uint32_t crc_tab[256];

static void crc_table(void) {
    if (crc_tab[1]) return;
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crc_tab[i] = c;
    }
}

/* FNV-1a, case-folded: FatFs paths are not case-sensitive */
static uint32_t path_hash(const char *p) {
    uint32_t h = 2166136261u;
    for (; *p; p++) {
        char c = *p;
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        h = (h ^ (uint8_t)c) * 16777619u;
    }
    return h;
}

static void remember(uint32_t hash, uint32_t size, uint32_t crc) {
    if (!crcs || ncrc >= CRC_MAX) return;
    crcs[ncrc].hash = hash, crcs[ncrc].size = size, crcs[ncrc].crc = crc;
    ncrc++;
}

void romdb_init(void) {
    crc_table();
    if (!crcs) crcs = frank_psram_malloc(CRC_MAX * sizeof *crcs);
    ncrc = 0;
    meta_init();
    FIL f;
    if (f_open(&f, CRC_FILE, FA_READ) != FR_OK) return;
    char line[320];
    while (f_gets(line, sizeof line, &f)) {
        char *e;
        uint32_t crc = (uint32_t)strtoul(line, &e, 16);
        uint32_t size = (uint32_t)strtoul(e, &e, 10);
        while (*e == ' ') e++;
        char *nl = strchr(e, '\n');
        if (nl) *nl = 0;
        if (*e) remember(path_hash(e), size, crc);
    }
    f_close(&f);
}

bool romdb_crc_known(const char *path, uint32_t size, uint32_t *crc) {
    uint32_t h = path_hash(path);
    for (int i = ncrc - 1; i >= 0; i--)
        if (crcs[i].hash == h && crcs[i].size == size) {
            *crc = crcs[i].crc;
            return true;
        }
    return false;
}

bool romdb_crc(const char *path, uint32_t size, uint32_t *crc) {
    if (romdb_crc_known(path, size, crc)) return true;
    FIL f;
    if (f_open(&f, path, FA_READ) != FR_OK) return false;
    static uint8_t buf[4096];
    uint32_t c = 0xFFFFFFFFu;
    UINT got;
    bool first = true;
    while (f_read(&f, buf, sizeof buf, &got) == FR_OK && got) {
        UINT i = first ? 16 : 0;   /* past the iNES header */
        first = false;
        for (; i < got; i++) c = crc_tab[(c ^ buf[i]) & 0xFF] ^ (c >> 8);
    }
    f_close(&f);
    *crc = ~c;
    remember(path_hash(path), size, *crc);
    if (f_open(&f, CRC_FILE, FA_WRITE | FA_OPEN_APPEND) == FR_OK) {
        f_printf(&f, "%08lX %lu %s\n", (unsigned long)*crc, (unsigned long)size, path);
        f_close(&f);
    }
    return true;
}

/* ---- the facts and the box art: /nes/metadata.bin (tools/mkmeta.py) ---- */

typedef struct {
    uint32_t crc, text_off, cover_off;
    uint16_t text_len, zero;
} meta_ent_t;
_Static_assert(sizeof(meta_ent_t) == 16, "metadata.bin's index entry");

static meta_ent_t *meta;   /* the index, PSRAM */
static uint32_t nmeta;

static void meta_init(void) {
    nmeta = 0;
    FIL f;
    if (f_open(&f, ROMDB_FILE, FA_READ) != FR_OK) return;
    uint8_t h[32];
    UINT got = 0;
    if (f_read(&f, h, sizeof h, &got) == FR_OK && got == sizeof h && !memcmp(h, "FNMD", 4) && (h[4] | h[5] << 8) == 1) {
        const uint32_t n = h[8] | h[9] << 8 | h[10] << 16 | (uint32_t)h[11] << 24;
        const uint32_t at = h[12] | h[13] << 8 | h[14] << 16 | (uint32_t)h[15] << 24;
        free(meta);
        meta = n ? frank_psram_malloc(n * sizeof *meta) : NULL;
        if (meta && f_lseek(&f, at) == FR_OK && f_read(&f, meta, n * sizeof *meta, &got) == FR_OK &&
            got == n * sizeof *meta)
            nmeta = n;
    }
    f_close(&f);
    printf("romdb: %s: %lu games\n", ROMDB_FILE, (unsigned long)nmeta);
}

static const meta_ent_t *meta_find(uint32_t crc) {
    uint32_t lo = 0, hi = nmeta;
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2;
        if (meta[mid].crc < crc) lo = mid + 1;
        else hi = mid;
    }
    return lo < nmeta && meta[lo].crc == crc ? &meta[lo] : NULL;
}

/* len bytes at off of metadata.bin */
static bool meta_read(uint32_t off, void *buf, UINT len) {
    FIL f;
    if (f_open(&f, ROMDB_FILE, FA_READ) != FR_OK) return false;
    UINT got = 0;
    bool ok = f_lseek(&f, off) == FR_OK && f_read(&f, buf, len, &got) == FR_OK && got == len;
    f_close(&f);
    return ok;
}

bool romdb_info(uint32_t crc, rom_info_t *info) {
    memset(info, 0, sizeof *info);
    const meta_ent_t *e = meta_find(crc);
    static char *text;   /* PSRAM */
    enum { TEXT_MAX = 2048 };
    if (!text) text = frank_psram_malloc(TEXT_MAX);
    if (!e || !text || e->text_len > TEXT_MAX - 1 || !meta_read(e->text_off, text, e->text_len)) return false;
    text[e->text_len] = 0;
    /* title, year, publisher, genre, players, description: each ended by a 0 */
    char *const out[6] = {info->title, info->year, info->publisher, info->genre, info->players, info->desc};
    const size_t size[6] = {sizeof info->title, sizeof info->year, sizeof info->publisher,
                            sizeof info->genre, sizeof info->players, sizeof info->desc};
    const char *p = text, *end = text + e->text_len;
    for (int i = 0; i < 6 && p < end; i++) {
        snprintf(out[i], size[i], "%s", p);
        p += strlen(p) + 1;
    }
    info->known = info->title[0] != 0;
    return info->known;
}

bool romdb_cover(uint32_t crc, art_t *art) {
    const meta_ent_t *e = meta_find(crc);
    uint8_t h[4];
    if (!e || !e->cover_off || !meta_read(e->cover_off, h, sizeof h)) return false;
    const int n = h[0], w = h[1], ht = h[2];
    if (!n || n > ART_MAX_COLORS || !w || w > ART_MAX_W || !ht || ht > ART_MAX_H) return false;
    static uint8_t *buf;   /* the palette and the picture as stored: PSRAM */
    if (!buf) buf = frank_psram_malloc(ART_MAX_COLORS * 3 + ART_MAX_W * ART_MAX_H);
    if (!buf || !meta_read(e->cover_off + 4, buf, (UINT)(n * 3 + w * ht))) return false;
    art->w = w, art->h = ht, art->ncolors = n;
    for (int i = 0; i < n; i++) art->pal[i] = (uint32_t)buf[3 * i] << 16 | buf[3 * i + 1] << 8 | buf[3 * i + 2];
    memcpy(art->px, buf + n * 3, (size_t)(w * ht));
    return true;
}
