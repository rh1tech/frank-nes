/*
 * frank-nes — the game's sound to frank-sdk's audio ring.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "nes_audio.h"

#include <stdio.h>

#include "app/settings.h"
#include "frank/audio.h"
#include "frank/video.h"

static int out = -1;
static uint32_t pushed, dropped;
static int peak;

void nes_audio_init(void) {
    out = frank_audio_init(FRANK_AUDIO_AUTO, NES_AUDIO_RATE);   /* the board's own; the settings then (apply_audio_out) */
    printf("audio: %s\n", out < 0 ? "none" : frank_audio_name());
}

/* DEL held at power-on (frank-sdk: plain DVI this boot, the sound moved off
 * HDMI): the setting back to Board and saved, so the next boots start in DVI
 * too (frank-blood's settings_dvi_check) */
void nes_audio_dvi_check(void) {
    static bool done;
    if (done || !frank_video_dvi_forced()) return;
    done = true;
    if (g_set.audio_out != AOUT_HDMI) return;
    g_set.audio_out = AOUT_AUTO;
    settings_save();
    printf("audio: DEL at power-on: the sound on the board's own output, saved\n");
}

void nes_audio_push(const int16_t *s, int n) {
    if (out < 0) return;
    uint32_t buf[128];
    while (n > 0) {
        int k = n < 128 ? n : 128;
        for (int i = 0; i < k; i++) {
            int a = s[i] < 0 ? -s[i] : s[i];
            if (a > peak) peak = a;
            buf[i] = (uint16_t)s[i] | (uint32_t)(uint16_t)s[i] << 16;
        }
        unsigned w = frank_audio_write(buf, (unsigned)k);   /* a full ring drops the rest: the video sets the pace */
        pushed += w;
        dropped += (unsigned)k - w;
        s += k;
        n -= k;
    }
}

void nes_audio_set_volume(int v) {
    if (v < 0) v = 0;
    if (v > 16) v = 16;
    frank_audio_set_volume((unsigned)(16 - v));
}

bool nes_audio_switch(int kind) {
    int r = frank_audio_switch((frank_audio_out_t)kind, NES_AUDIO_RATE);
    if (r < 0) return false;
    out = r;
    return true;
}

const char *nes_audio_name(void) { return out < 0 ? "none" : frank_audio_name(); }

void nes_audio_report(void) {
    printf("audio: %s, %lu frames queued, %lu dropped, %lu played, %u free, peak %d\n", nes_audio_name(),
           (unsigned long)pushed, (unsigned long)dropped, (unsigned long)frank_audio_consumed(), frank_audio_free(), peak);
    peak = 0;
}
