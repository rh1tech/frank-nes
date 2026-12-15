/*
 * frank-nes — the browser's look with made-up entries (see ui_demo.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ui_demo.h"

#include <stdio.h>
#include <string.h>

#include "browser_view.h"
#include "ui_core.h"

static void tag(const char *xml, const char *name, char *out, size_t n) {
    char open[32], close[32];
    snprintf(open, sizeof open, "<%s>", name);
    snprintf(close, sizeof close, "</%s>", name);
    const char *a = xml ? strstr(xml, open) : NULL, *b = a ? strstr(a, close) : NULL;
    out[0] = 0;
    if (!a || !b) return;
    a += strlen(open);
    size_t l = (size_t)(b - a) < n - 1 ? (size_t)(b - a) : n - 1;
    memcpy(out, a, l);
    out[l] = 0;
    bv_collapse_space(out);
}

static const bv_entry_t entries[] = {
    {"..", BV_UP, 0},
    {"Homebrew", BV_DIR, 0},
    {"Japan", BV_DIR, 0},
    {"Adventure Island (USA).nes", BV_ROM, 65552},
    {"Castlevania (USA).nes", BV_ROM, 131088},
    {"Contra (USA).nes", BV_ROM, 131088},
    {"Duck Tales (USA).nes", BV_ROM, 131088},
    {"Mega Man 3 (USA).nes", BV_ROM, 393232},
    {"Ninja Gaiden (USA).nes", BV_ROM, 262160},
    {"Super Mario Bros. 3 (USA) (Rev 1).nes", BV_ROM, 393232},
    {"Teenage Mutant Ninja Turtles (USA).nes", BV_ROM, 262160},
    {"The Legend of Zelda (USA).nes", BV_ROM, 131088},
    {"Zelda II - The Adventure of Link (USA).nes", BV_ROM, 262160},
    {"readme.txt", BV_FILE, 2210},
};

static const bv_entry_t *entry_at(int i, void *ctx) {
    (void)ctx;
    return &entries[i];
}

void ui_demo_browser(const art_t *art, const char *xml, int sel) {
    static char title[128], desc[1600], date[32], pub[64], genre[96], players[16];
    tag(xml, "name", title, sizeof title);
    tag(xml, "desc", desc, sizeof desc);
    tag(xml, "releasedate", date, sizeof date);
    date[4] = 0;
    tag(xml, "publisher", pub, sizeof pub);
    tag(xml, "genre", genre, sizeof genre);
    tag(xml, "players", players, sizeof players);

    theme_load_palette();
    if (art)
        for (int i = 0; i < art->ncolors; i++) pal_set(ART_BASE + i, art->pal[i]);
    else
        bv_placeholder_palette();
    bv_t v = {
        .path = "SD / NES / USA",
        .entry = entry_at,
        .count = (int)(sizeof entries / sizeof entries[0]),
        .sel = sel,
        .art = art,
        .title = title, .year = date, .publisher = pub, .genre = genre, .players = players, .desc = desc,
    };
    gfx_target(ui_back);
    bv_draw_page("M2", "0.01");
    bv_draw_list(&v);
    bv_draw_detail(&v, 0);
    bv_draw_footer(&v);
    gfx_target(NULL);
    ui_show(0);
    ui_present();
    ui_fade_in(16);
}
