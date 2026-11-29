/*
 * The boundary between the app and whatever runs it (the console, or the desktop harness).
 * The platform feeds input, the keyboard state and a renderer each frame, and pulls sound from
 * its audio thread.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "../gfx/vkr.h"
#include "../kbd/kbd.h"

#define F5_VERSION "0.9.0"
#define F5_BUILD 11

/* scePad button bits */
enum {
    PAD_L3 = 0x2, PAD_R3 = 0x4, PAD_OPTIONS = 0x8,
    PAD_UP = 0x10, PAD_RIGHT = 0x20, PAD_DOWN = 0x40, PAD_LEFT = 0x80,
    PAD_L2 = 0x100, PAD_R2 = 0x200, PAD_L1 = 0x400, PAD_R1 = 0x800,
    PAD_TRIANGLE = 0x1000, PAD_CIRCLE = 0x2000, PAD_CROSS = 0x4000, PAD_SQUARE = 0x8000,
    PAD_TOUCHPAD = 0x100000,
};

struct app_input {
    uint32_t held;      /* buttons down now (the left stick counts as the D-pad) */
    uint32_t pressed;   /* new this frame; the four directions repeat while held */
    bool connected;
    struct kbd_snapshot kbd;
};

struct app_env {
    char data_dir[200];   /* writable: roms/, downloads/, art/, config/, logs/, tmp/ */
    char asset_dir[200];  /* read only: /app0/assets on the console (db/zxdb.txt, demo/, fonts/) */
    void (*log)(char const *fmt, ...);
    bool threaded;        /* false: the harness steps the emulator itself */
};

struct app;

struct app *app_create(struct app_env const *env);
/* Updates and draws one frame. `now` is monotonic seconds. Must call vkr_begin_frame before drawing. */
void app_frame(struct app *a, struct app_input const *in, double now, struct vkr *r);
/* Called from the audio thread: fills `frames` stereo S16 frames at 48 kHz. */
void app_audio_pull(struct app *a, int16_t *lr, size_t frames);
/* True when the user chose to leave. */
bool app_wants_exit(struct app const *a);
/* Saves the settings and stops the emulator. */
void app_shutdown(struct app *a);
