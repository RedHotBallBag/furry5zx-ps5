/*
 * Runs the Spectrum on its own thread. The sound is the clock: a new frame is made when the audio
 * buffer runs low, so pictures and sound cannot drift apart.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include "core.h"

#define EMU_OUT_RATE 48000

struct emu_status {
    int model;
    bool tape_inserted, tape_playing, tape_loading;
    bool basic;
    unsigned frames;      /* Spectrum frames since the start */
    unsigned picture;     /* changes whenever there is a new picture */
    unsigned loads;       /* counts finished load requests */
    int load_result;      /* of the latest one: 0 failed, 1 snapshot, 2 tape, 3 disk */
    unsigned underruns;
    bool rewinding;
    unsigned rewind_ms;   /* how far back it can still go */
    unsigned states;      /* counts finished state requests */
    bool state_ok;        /* of the latest one */
    bool state_was_load;
};

/* One line of a cheat: the byte to put where. */
struct emu_poke {
    uint8_t bank;
    uint16_t address;
    uint8_t value;
};
#define EMU_TRAINERS 32
#define EMU_TRAINER_POKES 64

/* threaded false: nothing runs until emu_tick() is called (desktop tests). */
bool emu_start(char const *tmp_dir, void (*log)(char const *fmt, ...), bool threaded);
void emu_stop(void);
void emu_tick(void);

/* Keys held now; a key that is down for less than a frame is still seen. */
void emu_set_input(struct core_input const *in);
void emu_reset(int model);
/* model 0: as core_load(). */
void emu_load(char const *path, int model);
void emu_pause(bool paused);
void emu_tape_toggle(void);
void emu_fast_forward(bool on);
/* While on, the game runs backwards through the last half minute; off carries on from there. */
void emu_rewind(bool on);
/* false: tapes load almost at once. true: at their real speed, with the stripes and noise. */
void emu_classic_loading(bool on);

void emu_state(char const *path, bool load);
/* Switches a cheat on or off (off puts the old bytes back). Loading or resetting forgets them all. */
void emu_cheat(int slot, bool on, struct emu_poke const *pokes, int count);
void emu_status(struct emu_status *out);
/* Copies the newest picture (CORE_W x CORE_H). */
void emu_picture(uint32_t *out);
/* Called from the audio thread: stereo S16 at EMU_OUT_RATE. */
void emu_audio_pull(int16_t *lr, size_t frames);
