/*
 * Runs the emulator on its own thread with a pretend sound device pulling at the real rate, and
 * checks that it keeps time without running dry, also across a pause and a real-speed tape load.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdarg.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include "../core/emu.h"

static int failures;
static double loud;

static void quiet(char const *fmt, ...) { (void)fmt; }

static double
now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

/* pulls 256-frame grains on schedule, as the console's audio thread does */
static void
listen(double seconds)
{
    int16_t pcm[256 * 2];
    double start = now(), due = start;
    while (due - start < seconds) {
        emu_audio_pull(pcm, 256);
        for (int i = 0; i < 512; i++) {
            double v = pcm[i] < 0 ? -pcm[i] : pcm[i];
            loud = v > loud ? v : loud;
        }
        due += 256.0 / EMU_OUT_RATE;
        while (now() < due)
            usleep(500);
    }
}

static void
check(int ok, char const *what)
{
    printf("[test] real time: %s: %s\n", what, ok ? "ok" : "FAILED");
    failures += !ok;
}

int
main(int argc, char **argv)
{
    struct emu_status a, b;
    if (argc < 3)
        return 2;
    if (!emu_start(argv[1], quiet, true))
        return 1;
    listen(1.0);
    emu_status(&a);
    listen(4.0);
    emu_status(&b);
    double fps = (b.frames - a.frames) / 4.0;
    printf("[test] real time: %.1f frames a second, %u short reads\n", fps, b.underruns - a.underruns);
    check(fps > 48.5 && fps < 51.5, "keeps Spectrum speed");
    check(b.underruns - a.underruns < 5, "sound does not run dry");

    emu_pause(true);
    usleep(300 * 1000);
    emu_status(&a);
    usleep(300 * 1000);
    emu_status(&b);
    check(a.frames == b.frames, "pause stops it");
    emu_pause(false);

    emu_classic_loading(true);
    emu_load(argv[2], 0);
    loud = 0;
    listen(2.0);
    emu_status(&a);
    check(a.load_result == 2 && a.tape_playing, "a real-speed tape is still playing after two seconds");
    check(loud > 500, "and can be heard");
    emu_fast_forward(true);
    for (int i = 0; i < 40; i++) {
        listen(0.25);
        emu_status(&b);
        if (!b.tape_loading && !b.tape_playing)
            break;
    }
    emu_status(&b);
    check(b.frames - a.frames > 300, "fast forward runs ahead");
    emu_fast_forward(false);

    emu_load("/nonexistent.tap", 0);
    listen(3.5);
    emu_status(&b);
    check(b.load_result == 0 && b.basic, "after a bad file the machine is back in BASIC");
    emu_stop();
    return failures != 0;
}
