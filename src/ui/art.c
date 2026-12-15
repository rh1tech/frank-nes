/*
 * frank-nes — cover art: scale (bilinear) and reduce (median cut) an RGB555
 * picture to an indexed one (see art.h).
 *
 * Each pixel is one word, its colour in 5:5:5 (what either output shows of
 * it anyway) over its position: work[i] = rgb555 << 16 | i. A box is a run
 * of the work array, split at its median along its widest channel: the
 * median from a 32-bin histogram, then the run partitioned in place, so
 * every pass is sequential (the array is in PSRAM). Each box's colour is its
 * mean, and every pixel gets its box's index.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "art.h"

#include <string.h>

#include "ui_hal.h"

#define N_MAX (ART_MAX_W * ART_MAX_H)

static uint32_t *work;

static inline int chan(uint32_t w, int k) { return (int)(w >> (16 + 5 * k)) & 31; }   /* k: 0 b, 1 g, 2 r */

typedef struct {
    int start, end;   /* a run of work[] */
    int k, range;     /* its widest channel (weighted) and how wide */
} box_t;

static void measure(box_t *b) {
    int lo[3] = {31, 31, 31}, hi[3] = {0, 0, 0};
    for (int i = b->start; i < b->end; i++) {
        uint32_t w = work[i];
        for (int k = 0; k < 3; k++) {
            int v = chan(w, k);
            if (v < lo[k]) lo[k] = v;
            if (v > hi[k]) hi[k] = v;
        }
    }
    /* green counts most to the eye, blue least */
    static const int weight[3] = {2, 4, 3};
    b->range = -1;
    for (int k = 0; k < 3; k++) {
        int r = (hi[k] - lo[k]) * weight[k];
        if (r > b->range) b->range = r, b->k = k;
    }
}

/* the run split at its median along b->k; returns where the second half starts */
static int split(box_t *b) {
    int hist[32] = {0};
    const int k = b->k, n = b->end - b->start;
    for (int i = b->start; i < b->end; i++) hist[chan(work[i], k)]++;
    int cut = 0, below = 0;
    while (cut < 31 && below + hist[cut] <= n / 2) below += hist[cut++];
    if (below == 0) below += hist[cut++];   /* never an empty half */
    /* values < cut first */
    int i = b->start, j = b->end - 1;
    while (i <= j) {
        if (chan(work[i], k) < cut) {
            i++;
        } else {
            uint32_t t = work[i];
            work[i] = work[j];
            work[j--] = t;
        }
    }
    return i;
}

static inline uint32_t rgb555_to_888(uint16_t p) {
    uint32_t r = (p >> 10) & 31, g = (p >> 5) & 31, b = p & 31;
    return (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
}

static void scale(const uint16_t *src, int sw, int sh, int dw, int dh) {
    for (int y = 0; y < dh; y++) {
        int fy = (int)(((int64_t)(2 * y + 1) * sh * 128 / (2 * dh)) - 64);   /* source y, 1/128 px */
        if (fy < 0) fy = 0;
        int y0 = fy >> 7, wy = fy & 127, y1 = y0 + 1 < sh ? y0 + 1 : sh - 1;
        for (int x = 0; x < dw; x++) {
            int fx = (int)(((int64_t)(2 * x + 1) * sw * 128 / (2 * dw)) - 64);
            if (fx < 0) fx = 0;
            int x0 = fx >> 7, wx = fx & 127, x1 = x0 + 1 < sw ? x0 + 1 : sw - 1;
            uint32_t c00 = rgb555_to_888(src[y0 * sw + x0]), c01 = rgb555_to_888(src[y0 * sw + x1]);
            uint32_t c10 = rgb555_to_888(src[y1 * sw + x0]), c11 = rgb555_to_888(src[y1 * sw + x1]);
            uint32_t c555 = 0;
            for (int k = 0; k < 3; k++) {
                int sh8 = k * 8;
                int a = (c00 >> sh8) & 0xff, b = (c01 >> sh8) & 0xff, c = (c10 >> sh8) & 0xff, d = (c11 >> sh8) & 0xff;
                int top = a * (128 - wx) + b * wx, bot = c * (128 - wx) + d * wx;
                int v = (top * (128 - wy) + bot * wy + 8192) >> 14;   /* 0..255 */
                c555 |= (uint32_t)((v > 255 ? 255 : v) >> 3) << (5 * k);
            }
            int i = y * dw + x;
            work[i] = c555 << 16 | (uint32_t)i;
        }
    }
}

bool art_make(art_t *a, const uint16_t *src, int sw, int sh, int dw, int dh, int maxc) {
    if (dw < 1 || dh < 1 || dw > ART_MAX_W || dh > ART_MAX_H || sw < 1 || sh < 1) return false;
    if (maxc > ART_MAX_COLORS) maxc = ART_MAX_COLORS;
    if (!work) work = ui_hal_alloc(N_MAX * sizeof *work);
    if (!work) return false;
    const int n = dw * dh;
    scale(src, sw, sh, dw, dh);

    static box_t box[ART_MAX_COLORS];
    int nb = 1;
    box[0].start = 0, box[0].end = n;
    measure(&box[0]);
    while (nb < maxc) {
        /* the box to split: the widest, weighted by its size */
        int best = -1;
        int64_t score = 0;
        for (int i = 0; i < nb; i++) {
            int cnt = box[i].end - box[i].start;
            if (cnt < 2 || box[i].range <= 0) continue;
            int64_t s = (int64_t)box[i].range * box[i].range * cnt;
            if (s > score) score = s, best = i;
        }
        if (best < 0) break;
        box_t *b = &box[best];
        int mid = split(b);
        box[nb].start = mid, box[nb].end = b->end;
        b->end = mid;
        measure(b);
        measure(&box[nb]);
        nb++;
    }
    for (int i = 0; i < nb; i++) {
        uint32_t s[3] = {0, 0, 0};
        int cnt = box[i].end - box[i].start;
        for (int j = box[i].start; j < box[i].end; j++) {
            uint32_t w = work[j];
            for (int k = 0; k < 3; k++) s[k] += (uint32_t)chan(w, k);
            a->px[w & 0xffff] = (uint8_t)i;
        }
        uint32_t c = 0;
        for (int k = 0; k < 3; k++) {
            uint32_t v = (s[k] * 2 + (uint32_t)cnt) / (2 * (uint32_t)cnt);   /* 0..31, rounded */
            c |= (v << 3 | v >> 2) << (8 * k);
        }
        a->pal[i] = c;
    }
    a->w = dw, a->h = dh, a->ncolors = nb;
    return true;
}
