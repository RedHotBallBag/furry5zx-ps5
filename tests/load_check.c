/*
 * Loads each file named on the command line and reports what the core made of it.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <string.h>
#include "../core/core.h"

static void logline(char const *s) { (void)s; }

int
main(int argc, char **argv)
{
    static float sound[8192 * 2];
    struct core_input in = {.extended_key = -1};
    int failures = 0;
    if (argc < 3)
        return 2;
    core_init(argv[1], logline);
    for (int i = 2; i < argc; i++) {
        core_reset(48);
        /* a disk is asked for on a 48K, which must become a +3; the rest are asked for on a 128K */
        int disk = strstr(argv[i], ".dsk") != NULL, tape = strstr(argv[i], ".z80") == NULL;
        int rc = core_load(argv[i], disk ? 48 : 128);
        for (int f = 0; f < 400; f++) {
            core_frame(&in);
            core_audio_take(sound, 8192);
        }
        int lit = 0;
        for (int a = 0x4000; a < 0x5800; a++)
            lit += core_peek((uint16_t)a) != 0;
        char const *name = strrchr(argv[i], '/') ? strrchr(argv[i], '/') + 1 : argv[i];
        /* snapshots carry their own machine; tapes take the one asked for */
        int ok = rc > 0 && (disk ? core_model() == 300 : tape ? lit > 100 && core_model() == 128
                                                           : lit > 1000 && core_model() == 48);
        printf("[test] load %s: kind %d, machine %d, %d bytes lit: %s\n", name, rc, core_model(), lit,
               ok ? "ok" : "FAILED");
        failures += !ok;
    }
    return failures != 0;
}
