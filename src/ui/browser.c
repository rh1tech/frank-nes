/*
 * frank-nes — the ROM browser (see browser.h)
 *
 * The folder's entries live in PSRAM: an array, their names in a pool.
 * Every frame the loop reads the buttons, moves the choice, and redraws
 * what changed into ui_back, then copies those rectangles in after the
 * vertical blank. The detail column fades: out as soon as the choice moves,
 * in once it has rested (the CRC, facts and art are read then), its text
 * through text_level_max and its picture and shadow through the palette.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "browser.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app/romdb.h"
#include "app/settings.h"
#include "browser_view.h"
#include "ff.h"
#include "ui_core.h"

#define MAX_ENTRIES 4096
#define POOL_BYTES (256 * 1024)
#define REST_MS 140   /* the choice still this long: its details are read */

typedef struct {
    uint32_t name;   /* offset in pool */
    uint32_t size;
    uint8_t kind;    /* bv_kind_t */
} ent_t;

static ent_t *ents;
static char *pool;
static int nent;
static uint32_t pool_used;
static char dir[256];
static int sel, top;
/* the emulator's own folders in /nes (sdcard/README.md), not games; gamepads: murmnes's */
static bool is_own_folder(const char *name) {
    static const char *const own[] = {"metadata", "palettes", "cheats", "overrides", "gamepads"};
    for (unsigned i = 0; i < sizeof own / sizeof own[0]; i++)
        if (!strcasecmp(name, own[i])) return true;
    return false;
}

static bool have_dir;

static const char *name_of(int i) { return pool + ents[i].name; }

static const bv_entry_t *entry_at(int i, void *ctx) {
    (void)ctx;
    static bv_entry_t e;
    e.name = name_of(i);
    e.kind = (bv_kind_t)ents[i].kind;
    e.size = ents[i].size;
    return &e;
}

/* ---- the folder ---- */

static bool is_rom(const char *n) {
    size_t l = strlen(n);
    return l > 4 && !strcasecmp(n + l - 4, ".nes");
}

static int cmp_ent(const void *a, const void *b) {
    const ent_t *x = a, *y = b;
    if (x->kind != y->kind) return x->kind - y->kind;   /* .., folders, ROMs */
    return strcasecmp(pool + x->name, pool + y->name);
}

static void add(const char *name, bv_kind_t kind, uint32_t size) {
    size_t l = strlen(name) + 1;
    if (nent >= MAX_ENTRIES || pool_used + l > POOL_BYTES) return;
    memcpy(pool + pool_used, name, l);
    ents[nent].name = pool_used;
    ents[nent].kind = (uint8_t)kind;
    ents[nent].size = size;
    pool_used += (uint32_t)l;
    nent++;
}

static bool load_dir(const char *path) {
    if (!ents) ents = ui_hal_alloc(MAX_ENTRIES * sizeof *ents);
    if (!pool) pool = ui_hal_alloc(POOL_BYTES);
    FFDIR d;
    if (!ents || !pool || f_opendir(&d, path) != FR_OK) return false;
    nent = 0;
    pool_used = 0;
    snprintf(dir, sizeof dir, "%s", path);
    if (strcmp(dir, "/")) add("..", BV_UP, 0);
    FILINFO fi;
    while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
        if (fi.fname[0] == '.' || fi.fattrib & (AM_HID | AM_SYS)) continue;   /* hidden; macOS's ._ files too */
        if (fi.fattrib & AM_DIR) {
            if (!strcasecmp(fi.fname, "System Volume Information")) continue;
            /* the emulators' own data in /nes, not games */
            if (!strcasecmp(dir, "/nes") && is_own_folder(fi.fname)) continue;
            add(fi.fname, BV_DIR, 0);
        } else if (is_rom(fi.fname)) {
            add(fi.fname, BV_ROM, (uint32_t)fi.fsize);
        }
    }
    f_closedir(&d);
    qsort(ents, (size_t)nent, sizeof *ents, cmp_ent);
    sel = top = 0;
    have_dir = true;
    return true;
}

static void child_path(char *out, size_t n, const char *name) {
    snprintf(out, n, "%s%s%s", dir, strcmp(dir, "/") ? "/" : "", name);
}

static int find_name(const char *name) {
    for (int i = 0; i < nent; i++)
        if (!strcasecmp(name_of(i), name)) return i;
    return -1;
}

static void keep_in_view(void) {
    if (sel < top) top = sel;
    if (sel >= top + BV_ROWS) top = sel - BV_ROWS + 1;
    if (top > nent - BV_ROWS) top = nent - BV_ROWS;
    if (top < 0) top = 0;
}

/* "SD / nes / USA" */
static void crumbs(char *out, size_t n) {
    snprintf(out, n, "SD");
    const char *p = dir;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        const char *e = strchr(p, '/');
        int l = e ? (int)(e - p) : (int)strlen(p);
        snprintf(out + strlen(out), n - strlen(out), " / %.*s", l, p);
        p += l;
    }
}

/* ---- the chosen entry's details ---- */

static art_t *art;            /* PSRAM */
static rom_info_t info;
static bool have_art;

static void load_detail(int i) {
    have_art = false;
    memset(&info, 0, sizeof info);
    if (i < 0 || i >= nent || ents[i].kind != BV_ROM) return;
    if (!art) art = ui_hal_alloc(sizeof *art);
    char path[300];
    child_path(path, sizeof path, name_of(i));
    uint32_t crc;
    if (!romdb_crc(path, ents[i].size, &crc)) return;
    romdb_info(crc, &info);
    have_art = art && romdb_cover(crc, art);
}

static void detail_palette(void) {
    if (have_art)
        for (int i = 0; i < art->ncolors; i++) pal_set(ART_BASE + i, art->pal[i]);
    else
        bv_placeholder_palette();
}

/* ---- drawing ---- */

static char crumb_text[300];

static bv_t view(int detail_for) {
    bv_t v = {
        .path = crumb_text,
        .entry = entry_at,
        .count = nent,
        .sel = sel,
        .top = top,
    };
    /* the details read are detail_for's, also while they fade out */
    if (detail_for >= 0 && have_art) v.art = art;
    if (detail_for >= 0 && info.known) {
        v.title = info.title, v.year = info.year, v.publisher = info.publisher;
        v.genre = info.genre, v.players = info.players, v.desc = info.desc;
    }
    return v;
}

static void draw_list(void) {
    ui_back_restore(BV_LIST_RECT);
    bv_t v = view(-1);
    gfx_target(ui_back);
    bv_draw_list(&v);
    gfx_target(NULL);
}

static void draw_footer(void) {
    ui_back_restore(BV_FOOTER_RECT);
    bv_t v = view(-1);
    gfx_target(ui_back);
    bv_draw_footer(&v);
    gfx_target(NULL);
}

/* the detail at level 0..15 (0: nothing), its art's palette faded with it */
static void draw_detail(int detail_for, int level) {
    ui_back_restore(BV_DETAIL_RECT);
    if (level > 0 && detail_for >= 0 && detail_for < nent) {
        bv_t v = view(detail_for);
        v.sel = detail_for;
        gfx_target(ui_back);
        text_level_max(level);
        bv_draw_detail(&v, (15 - level) * 2);   /* the art drifts in from the right */
        text_level_max(15);
        gfx_target(NULL);
    }
    pal_begin();
    int k = level * 256 / 15;
    pal_fade(ART_BASE, ART_COLORS, RGB_PAGE, k);
    pal_fade(RAMP_SHADOW, 16, RGB_PAGE, k);
    pal_end();
}

/* ---- the loop ---- */

browser_result_t browser_run(char *path, size_t n, const char *board, const char *version,
                             bool (*interrupted)(void)) {
    if (!have_dir) {
        if (!load_dir(g_set.last_dir) && !load_dir("/nes")) load_dir("/");
        int i = g_set.last_file[0] ? find_name(g_set.last_file) : -1;
        if (i >= 0) sel = i;
    }
    keep_in_view();
    crumbs(crumb_text, sizeof crumb_text);

    /* the whole screen, then faded in */
    theme_load_palette();
    gfx_target(ui_bg);
    bv_draw_page(board, version);
    gfx_target(NULL);
    memcpy(ui_back, ui_bg, GFX_W * GFX_H);
    load_detail(sel);
    detail_palette();
    int detail_for = sel, level = 15, target = 15;
    draw_list();
    draw_footer();
    draw_detail(detail_for, level);
    ui_show(0);
    ui_present();
    ui_fade_in(14);
    ui_input_flush();

    uint32_t moved_at = ui_hal_ms();
    char typed[16] = "";
    uint32_t typed_at = 0;
    for (;;) {
        uint32_t held, in = ui_input(&held), now = ui_hal_ms();
        bool list_dirty = false, footer_dirty = ui_hints_stale(), detail_dirty = false;
        int old = sel;

        if (in & UI_BTN_UP) sel--;
        if (in & UI_BTN_DOWN) sel++;
        if (in & (UI_BTN_L | UI_BTN_LEFT)) sel -= BV_ROWS;
        if (in & (UI_BTN_R | UI_BTN_RIGHT)) sel += BV_ROWS;
        if (in & (UI_BTN_UP | UI_BTN_DOWN)) {   /* the ends wrap round */
            if (sel < 0) sel = nent - 1;
            if (sel >= nent) sel = 0;
        }
        if (sel < 0) sel = 0;
        if (sel >= nent) sel = nent ? nent - 1 : 0;

        /* typing: the first entry that starts with what was typed */
        int ch = ui_hal_char();
        if (ch) {
            if (now - typed_at > 1000) typed[0] = 0;
            typed_at = now;
            size_t l = strlen(typed);
            if (l + 1 < sizeof typed) typed[l] = (char)ch, typed[l + 1] = 0;
            for (int i = 0; i < nent; i++)
                if (ents[i].kind != BV_UP && !strncasecmp(name_of(i), typed, strlen(typed))) {
                    sel = i;
                    break;
                }
        }

        bool open = (in & UI_BTN_A) && nent;
        bool back = (in & UI_BTN_B) && strcmp(dir, "/");
        if (open && ents[sel].kind == BV_ROM) {
            child_path(path, n, name_of(sel));
            snprintf(g_set.last_dir, sizeof g_set.last_dir, "%s", dir);
            snprintf(g_set.last_file, sizeof g_set.last_file, "%s", name_of(sel));
            ui_fade_out(12);
            return BROWSER_PLAY;
        }
        if (in & UI_BTN_MENU) {
            ui_fade_out(10);
            return BROWSER_SETTINGS;
        }
        if (interrupted && interrupted()) {
            ui_fade_out(8);
            return BROWSER_INTERRUPTED;
        }
        if ((open && (ents[sel].kind == BV_DIR || ents[sel].kind == BV_UP)) || back) {
            char next[256], from[128] = "";
            if (back || ents[sel].kind == BV_UP) {
                /* up: the folder we leave is chosen there */
                snprintf(next, sizeof next, "%s", dir);
                char *slash = strrchr(next, '/');
                snprintf(from, sizeof from, "%s", slash ? slash + 1 : "");
                if (slash == next) next[1] = 0;
                else if (slash) *slash = 0;
            } else {
                child_path(next, sizeof next, name_of(sel));
            }
            /* the detail out quickly, then the new folder */
            for (; level > 0; level = level > 5 ? level - 5 : 0) {
                draw_detail(detail_for, level);
                ui_hal_wait_vblank();
                ui_copy_rect(BV_DETAIL_RECT);
            }
            if (load_dir(next)) {
                int i = from[0] ? find_name(from) : -1;
                if (i >= 0) sel = i;
                keep_in_view();
                crumbs(crumb_text, sizeof crumb_text);
            }
            detail_for = -1;
            target = 0;
            moved_at = now;
            list_dirty = footer_dirty = true;
            old = -1;
        }

        if (sel != old) {
            keep_in_view();
            list_dirty = footer_dirty = true;
            moved_at = now;
            target = 0;   /* the old details out */
        }

        /* the details of a choice that has rested, read once the old ones are out */
        if (detail_for != sel && level == 0 && now - moved_at >= REST_MS && !(held & (UI_BTN_UP | UI_BTN_DOWN))) {
            load_detail(sel);
            detail_palette();
            detail_for = sel;
            target = 15;
        }
        if (detail_for == sel && level == 0 && target == 0) target = 15;   /* moved back to it */
        if (level != target) {
            level = target > level ? (level + 3 > 15 ? 15 : level + 3) : (level > 5 ? level - 5 : 0);
            detail_dirty = true;
        }

        if (list_dirty) draw_list();
        if (footer_dirty) draw_footer();
        if (detail_dirty) draw_detail(detail_for, level);
        ui_hal_wait_vblank();
        if (list_dirty) ui_copy_rect(BV_LIST_RECT);
        if (footer_dirty) ui_copy_rect(BV_FOOTER_RECT);
        if (detail_dirty) ui_copy_rect(BV_DETAIL_RECT);
    }
}
