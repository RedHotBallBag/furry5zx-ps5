/*
 * The Spectrum, as the app sees it. One machine per process; every call must come from the same
 * thread (emu.c owns that thread).
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CORE_W 384
#define CORE_H 303
#define CORE_RATE 44100

/* The 40 keys, in the order Spectral numbers them. */
enum core_key {
    CK_0, CK_1, CK_2, CK_3, CK_4, CK_5, CK_6, CK_7, CK_8, CK_9,
    CK_A, CK_B, CK_C, CK_D, CK_E, CK_F, CK_G, CK_H, CK_I, CK_J, CK_K, CK_L, CK_M,
    CK_N, CK_O, CK_P, CK_Q, CK_R, CK_S, CK_T, CK_U, CK_V, CK_W, CK_X, CK_Y, CK_Z,
    CK_SPACE, CK_ENTER, CK_CAPS, CK_SYMBOL, CK_COUNT
};
#define CK_BIT(k) (1ull << (k))

enum core_joystick { CJ_KEMPSTON, CJ_SINCLAIR1, CJ_CURSOR, CJ_QAOPM, CJ_COUNT };
enum { CJ_UP = 1, CJ_DOWN = 2, CJ_LEFT = 4, CJ_RIGHT = 8, CJ_FIRE = 16 };

struct core_input {
    uint64_t keys;       /* CK_BIT() of every key held */
    unsigned joy;        /* CJ_UP... */
    enum core_joystick joy_type;
    int extended_key;    /* a core_key to type in extended mode with SYMBOL SHIFT (BASIC only), or -1 */
};

/* tmp_dir must be writable: archives are unpacked there. */
void core_init(char const *tmp_dir, void (*log)(char const *line));
/* Power cycle as the given machine: 48, 128, 200 (+2) or 300 (+3). */
void core_reset(int model);
int core_model(void);
/* A tape, snapshot, +3 disk, or a zip of one; model 0 lets the file's name decide, or keeps the
 * machine. A snapshot always gets its own machine, and a disk a +3. Returns 0 on failure, else 1 snapshot, 2 tape, 3 disk. */
int core_load(char const *path, int model);
/* One television frame (a fiftieth of a second of Spectrum time). */
void core_frame(struct core_input const *in);
/* The picture of the last frame: CORE_W x CORE_H, RGBA. */
uint32_t const *core_pixels(void);
/* Takes up to max stereo frames of the sound made since the last call, at CORE_RATE. */
size_t core_audio_take(float *lr, size_t max);

bool core_tape_inserted(void);
bool core_tape_playing(void);
bool core_tape_loading(void); /* playing and the machine is listening */
void core_tape_toggle(void);
/* true: standard tapes load at their real speed instead of being copied straight into memory. */
void core_classic_loading(bool on);
bool core_basic_mode(void);
/* The whole machine to a file and back. The tape in the deck stays; its position is restored. */
bool core_state_save(char const *path);
bool core_state_load(char const *path);
/* The same in memory, for rewind. Save returns the length used, or 0 if it does not fit. */
#define CORE_SNAPSHOT_MAX (360u * 1024u)
size_t core_snapshot_save(void *buffer, size_t size);
bool core_snapshot_load(void const *buffer, size_t length);
/* Cheats. Bank 0 to 7 is a RAM page; 8 or more means the address as the processor sees it now. */
uint8_t core_peek_bank(int bank, uint16_t address);
void core_poke(int bank, uint16_t address, uint8_t value);
/* Memory, for tests. */
uint8_t core_peek(uint16_t address);
