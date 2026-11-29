/*
 * Headless check of the Spectrum core: every machine boots, typing reaches BASIC, our demo tape
 * loads and runs, and sound comes out at the right rate. Writes the pictures as PPM files.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/core.h"

static struct core_input in = {.extended_key = -1};
static float audio[8192 * 2];
static size_t samples;
static double loudest;
static int failures;
static char const *outdir;

static void logline(char const *s) { (void)s; }

static void
run(int frames)
{
    for (int i = 0; i < frames; i++) {
        core_frame(&in);
        size_t n = core_audio_take(audio, 8192);
        samples += n;
        for (size_t k = 0; k < n * 2; k++) {
            double v = audio[k] < 0 ? -audio[k] : audio[k];
            if (v > loudest)
                loudest = v;
        }
    }
}

static void
tap(uint64_t keys)
{
    in.keys = keys;
    run(4);
    in.keys = 0;
    run(6);
}

static void
shot(char const *name)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.ppm", outdir, name);
    FILE *f = fopen(path, "wb");
    if (!f)
        return;
    uint32_t const *p = core_pixels();
    fprintf(f, "P6\n%d %d\n255\n", CORE_W, CORE_H);
    for (int i = 0; i < CORE_W * CORE_H; i++)
        fwrite(&p[i], 1, 3, f);
    fclose(f);
}

static void
check(int ok, char const *what)
{
    printf("[test] core: %s: %s\n", what, ok ? "ok" : "FAILED");
    failures += !ok;
}

static int
screen_used(void)
{
    int n = 0;
    for (int a = 0x4000; a < 0x5800; a++)
        n += core_peek((uint16_t)a) != 0;
    return n;
}

int
main(int argc, char **argv)
{
    if (argc < 4) {
        fprintf(stderr, "usage: core_runner <tmp-dir> <demo.tap> <shot-dir>\n");
        return 2;
    }
    outdir = argv[3];
    core_init(argv[1], logline);

    static int const models[] = {48, 128, 200, 300};
    for (int m = 0; m < 4; m++) {
        char name[64];
        core_reset(models[m]);
        run(250);
        snprintf(name, sizeof(name), "core_boot_%d", models[m]);
        shot(name);
        snprintf(name, sizeof(name), "%d boots to a screen (%d bytes lit)", models[m], screen_used());
        check(screen_used() > 100 && core_model() == models[m], name);
    }

    core_reset(48);
    run(150);
    check(core_basic_mode(), "48 sits in BASIC");
    tap(CK_BIT(CK_B)); /* BORDER */
    tap(CK_BIT(CK_2));
    tap(CK_BIT(CK_ENTER));
    run(10);
    check((core_peek(0x5C48) & 0x38) == 0x10, "typing BORDER 2 turns the border red");
    shot("core_border");

    samples = 0;
    run(500);
    double rate = (double)samples / 500.0;
    printf("[test] core: %.1f sound frames per picture\n", rate);
    check(rate > 870 && rate < 900, "sound at 44.1 kHz");

    loudest = 0;
    check(core_load(argv[2], 0) == 2, "demo tape recognised");
    check(core_tape_inserted(), "tape inserted");
    /* the title bar of the keyboard test, then the box it types into */
    int frames = 0;
    while (frames < 6000 && core_peek(0x5800 + 16 * 32 + 1) != 0x4f) {
        run(10);
        frames += 10;
    }
    printf("[test] core: demo running after %d frames\n", frames);
    run(100);
    check(core_peek(0x5800 + 11 * 32) == 0x57, "demo tape loads and runs");
    check(loudest > 0.02, "the demo is audible");
    in.keys = CK_BIT(CK_Q);
    run(20);
    in.keys = 0;
    run(30);
    shot("core_demo");
    int lit = 0;
    for (int line = 0; line < 6; line++) /* character row 16, first column of the box */
        lit += core_peek((uint16_t)(0x5000 + line * 256 + 1)) != 0;
    check(lit > 2, "the demo answers a key");

    /* a saved state brings the machine back as it was */
    char state[600];
    snprintf(state, sizeof(state), "%s/runner.state", argv[1]);
    check(core_state_save(state), "saves a state");
    uint8_t title = core_peek(0x5800 + 11 * 32);
    core_poke(8, 0x5800 + 11 * 32, 0x12);
    check(core_peek(0x5800 + 11 * 32) == 0x12, "a poke changes memory");
    core_reset(128);
    run(100);
    check(core_state_load(state), "loads the state");
    run(2);
    check(core_model() == 48 && core_peek(0x5800 + 11 * 32) == title, "the machine and its memory are back");
    shot("core_state");
    in.keys = CK_BIT(CK_W);
    run(20);
    in.keys = 0;
    run(30);
    lit = 0;
    for (int line = 0; line < 8; line++) /* the second letter of the box */
        lit += core_peek((uint16_t)(0x5000 + line * 256 + 2)) != 0;
    check(lit > 2, "and the program carries on from there");
    check(!core_state_load("/nonexistent.state"), "a missing state is refused");

    FILE *junk = fopen("/dev/null", "r");
    if (junk)
        fclose(junk);
    check(core_load("/nonexistent/file.tap", 0) == 0, "a missing file is refused");
    return failures != 0;
}
