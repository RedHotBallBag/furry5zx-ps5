/*
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "emu.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define RING 16384                       /* stereo frames, a power of two */
#define TARGET (EMU_OUT_RATE * 7 / 100)  /* keep about 70 ms of sound ready */
#define MIN_HOLD 2                       /* frames a tapped key stays down */
#define FRAME_NS 19968000ll              /* one Spectrum frame */
#define KEEP_EVERY 10                    /* frames between the moments kept for rewind: a fifth of a second */
#define KEPT 150                         /* half a minute of them, about 50 MB */
#define BACK_NS 80000000ll               /* time between steps back: two and a half times real speed */

static struct {
    pthread_mutex_t lock; /* requests, input, picture, status and the sound ring */
    pthread_t thread;
    bool threaded;
    atomic_bool quit;
    void (*log)(char const *fmt, ...);

    /* requests from the app */
    struct core_input input;
    uint64_t tapped_keys;
    unsigned tapped_joy;
    int tapped_extended;
    int want_model, want_load_model;
    char want_load[600];
    bool want_tape, paused, fast, classic, classic_changed, rewind;

    struct emu_status status;
    char state_path[600];
    int want_state; /* 1 save, 2 load */
    struct {
        struct emu_poke poke[EMU_TRAINER_POKES];
        uint8_t old[EMU_TRAINER_POKES];
        int count;
        bool on, want;
    } cheat[EMU_TRAINERS];
    uint32_t picture[CORE_W * CORE_H];

    int16_t ring[RING * 2];
    unsigned head, tail; /* written and read, counting up */
    int64_t last_pull;   /* when the audio thread last asked */
    int64_t next_frame;  /* clock pacing when nobody listens */

    /* the emulator thread's own */
    unsigned hold[CK_COUNT], joy_hold[5];
    double phase;
    float last[2];
    unsigned char *kept; /* KEPT slots of CORE_SNAPSHOT_MAX bytes, or NULL */
    size_t kept_len[KEPT];
    unsigned kept_next, kept_count, since_kept;
    bool going_back;
    int64_t next_back;
} g = {.lock = PTHREAD_MUTEX_INITIALIZER};

#define LOCKED(code)                 \
    do {                             \
        pthread_mutex_lock(&g.lock); \
        code;                        \
        pthread_mutex_unlock(&g.lock); \
    } while (0)

static int64_t
now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000ll + ts.tv_nsec;
}

static void
core_log(char const *line)
{
    if (g.log)
        g.log("core: %s", line);
}

/* 44.1 kHz from the core to 48 kHz in the ring, straight-line interpolation. Lock held. */
static void
push_sound(float const *in, size_t n)
{
    double const step = (double)CORE_RATE / EMU_OUT_RATE;
    for (size_t i = 0; i < n; i++) {
        while (g.phase < 1.0) {
            if (g.head - g.tail < RING) {
                for (int c = 0; c < 2; c++) {
                    float v = g.last[c] + (in[i * 2 + c] - g.last[c]) * (float)g.phase;
                    v = v > 1.0f ? 1.0f : v < -1.0f ? -1.0f : v;
                    g.ring[(g.head % RING) * 2 + c] = (int16_t)(v * 26000.0f);
                }
                g.head++;
            }
            g.phase += step;
        }
        g.phase -= 1.0;
        g.last[0] = in[i * 2];
        g.last[1] = in[i * 2 + 1];
    }
}

/* One Spectrum frame with the keys as they stand. */
static void
run_frame(bool with_sound)
{
    static float sound[8192 * 2];
    struct core_input in;
    uint64_t tapped;
    unsigned tapped_joy;

    pthread_mutex_lock(&g.lock);
    in = g.input;
    tapped = g.tapped_keys;
    tapped_joy = g.tapped_joy;
    if (g.tapped_extended >= 0)
        in.extended_key = g.tapped_extended;
    g.tapped_keys = 0;
    g.tapped_joy = 0;
    g.tapped_extended = -1;
    pthread_mutex_unlock(&g.lock);

    for (int k = 0; k < CK_COUNT; k++) {
        if (tapped & CK_BIT(k))
            g.hold[k] = MIN_HOLD;
        if (g.hold[k]) {
            in.keys |= CK_BIT(k);
            g.hold[k]--;
        }
    }
    for (int b = 0; b < 5; b++) {
        if (tapped_joy & (1u << b))
            g.joy_hold[b] = MIN_HOLD;
        if (g.joy_hold[b]) {
            in.joy |= 1u << b;
            g.joy_hold[b]--;
        }
    }
    core_frame(&in);
    size_t n = core_audio_take(sound, 8192);

    pthread_mutex_lock(&g.lock);
    if (with_sound)
        push_sound(sound, n);
    g.status.frames++;
    pthread_mutex_unlock(&g.lock);
}

/* Forgets the way back: what came before belongs to another program or machine. */
static void
forget_past(void)
{
    g.kept_count = g.since_kept = 0;
    LOCKED(g.status.rewind_ms = 0);
}

static void
keep_moment(void)
{
    if (!g.kept || ++g.since_kept < KEEP_EVERY)
        return;
    g.since_kept = 0;
    g.kept_len[g.kept_next] = core_snapshot_save(g.kept + (size_t)g.kept_next * CORE_SNAPSHOT_MAX, CORE_SNAPSHOT_MAX);
    if (!g.kept_len[g.kept_next])
        return;
    g.kept_next = (g.kept_next + 1) % KEPT;
    if (g.kept_count < KEPT)
        g.kept_count++;
    LOCKED(g.status.rewind_ms = g.kept_count * KEEP_EVERY * 20);
}

static void
publish(void)
{
    struct emu_status s;
    s.model = core_model();
    s.tape_inserted = core_tape_inserted();
    s.tape_playing = core_tape_playing();
    s.tape_loading = core_tape_loading();
    s.basic = core_basic_mode();
    pthread_mutex_lock(&g.lock);
    memcpy(g.picture, core_pixels(), sizeof(g.picture));
    g.status.model = s.model;
    g.status.tape_inserted = s.tape_inserted;
    g.status.tape_playing = s.tape_playing;
    g.status.tape_loading = s.tape_loading;
    g.status.basic = s.basic;
    g.status.picture++;
    pthread_mutex_unlock(&g.lock);
}

/* Brings the machine's memory into line with the cheats asked for. */
static bool
apply_cheats(void)
{
    bool did = false;
    pthread_mutex_lock(&g.lock);
    for (int i = 0; i < EMU_TRAINERS; i++) {
        if (g.cheat[i].on == g.cheat[i].want)
            continue;
        if (g.cheat[i].want) {
            for (int k = 0; k < g.cheat[i].count; k++) {
                struct emu_poke const *p = &g.cheat[i].poke[k];
                g.cheat[i].old[k] = core_peek_bank(p->bank, p->address);
                core_poke(p->bank, p->address, p->value);
            }
        } else {
            for (int k = g.cheat[i].count; k-- > 0;)
                core_poke(g.cheat[i].poke[k].bank, g.cheat[i].poke[k].address, g.cheat[i].old[k]);
        }
        g.cheat[i].on = g.cheat[i].want;
        did = true;
    }
    pthread_mutex_unlock(&g.lock);
    return did;
}

static void
forget_cheats(void)
{
    pthread_mutex_lock(&g.lock);
    memset(g.cheat, 0, sizeof(g.cheat));
    pthread_mutex_unlock(&g.lock);
}

/*
 * One step back: the newest moment kept is restored and shown. The oldest one stays, so holding on
 * stops there.
 */
static void
step_back(void)
{
    if (!g.kept_count)
        return;
    unsigned at = (g.kept_next + KEPT - 1) % KEPT;
    if (!core_snapshot_load(g.kept + (size_t)at * CORE_SNAPSHOT_MAX, g.kept_len[at]))
        return;
    if (g.kept_count > 1) {
        g.kept_next = at;
        g.kept_count--;
    }
    g.since_kept = 0;
    /* cheats that are on stay on */
    pthread_mutex_lock(&g.lock);
    for (int i = 0; i < EMU_TRAINERS; i++)
        if (g.cheat[i].on)
            for (int k = 0; k < g.cheat[i].count; k++)
                core_poke(g.cheat[i].poke[k].bank, g.cheat[i].poke[k].address, g.cheat[i].poke[k].value);
    g.status.rewind_ms = (g.kept_count - 1) * KEEP_EVERY * 20;
    pthread_mutex_unlock(&g.lock);
    /* one frame to draw the picture, with nothing pressed and no sound */
    static float sound[8192 * 2];
    struct core_input none = {.extended_key = -1};
    core_frame(&none);
    core_audio_take(sound, 8192);
    publish();
}

/* Carries out requests, then runs a frame if one is due. Returns whether it did anything. */
static bool
step(void)
{
    char path[600];
    int model, load_model;
    bool tape, paused, fast, classic, classic_changed, rewind;
    unsigned ready;
    int64_t now = now_ns();

    pthread_mutex_lock(&g.lock);
    model = g.want_model;
    g.want_model = 0;
    memcpy(path, g.want_load, sizeof(path));
    g.want_load[0] = 0;
    load_model = g.want_load_model;
    tape = g.want_tape;
    g.want_tape = false;
    paused = g.paused;
    fast = g.fast;
    classic = g.classic;
    classic_changed = g.classic_changed;
    g.classic_changed = false;
    rewind = g.rewind;
    ready = g.head - g.tail;
    bool listening = now - g.last_pull < 300000000ll;
    pthread_mutex_unlock(&g.lock);

    bool did = false;
    if (classic_changed)
        core_classic_loading(classic);
    if (model || path[0]) {
        forget_cheats();
        forget_past();
    }
    if (model) {
        core_reset(model);
        g.log("machine reset: %d", model);
        did = true;
    }
    if (path[0]) {
        int before = core_model();
        int rc = core_load(path, load_model);
        g.log("load %s -> %d (machine %d)", path, rc, core_model());
        if (!rc) /* the core restarts the machine before it knows whether the file is any good */
            core_reset(before);
        pthread_mutex_lock(&g.lock);
        g.status.load_result = rc;
        g.status.loads++;
        pthread_mutex_unlock(&g.lock);
        did = true;
    }
    if (tape) {
        core_tape_toggle();
        did = true;
    }
    int state = 0;
    char state_path[600];
    pthread_mutex_lock(&g.lock);
    state = g.want_state;
    g.want_state = 0;
    memcpy(state_path, g.state_path, sizeof(state_path));
    pthread_mutex_unlock(&g.lock);
    if (state) {
        bool ok = state == 2 ? core_state_load(state_path) : core_state_save(state_path);
        g.log("state %s %s -> %d", state == 2 ? "load" : "save", state_path, ok);
        if (ok && state == 2) {
            forget_cheats(); /* the state has its own memory */
            forget_past();
        }
        pthread_mutex_lock(&g.lock);
        g.status.states++;
        g.status.state_ok = ok;
        g.status.state_was_load = state == 2;
        pthread_mutex_unlock(&g.lock);
        did = true;
    }
    did |= apply_cheats();
    if (did)
        publish();
    if (paused)
        return did;

    if (rewind && g.kept) {
        if (!g.going_back) {
            g.going_back = true;
            g.next_back = now;
            LOCKED(g.status.rewinding = true; g.tail = g.head);
        }
        if (now < g.next_back && g.threaded)
            return did;
        g.next_back = now + BACK_NS;
        step_back();
        return true;
    }
    if (g.going_back) {
        g.going_back = false;
        memset(g.hold, 0, sizeof(g.hold));
        memset(g.joy_hold, 0, sizeof(g.joy_hold));
        LOCKED(g.status.rewinding = false);
        g.next_frame = now;
    }

    bool hurry = fast || (!classic && core_tape_loading());
    if (hurry) {
        /* as many frames as fit in a short slice; their sound is dropped */
        int64_t end = now + 12000000ll;
        int n = 0;
        do {
            run_frame(false);
            keep_moment();
            n++;
        } while (now_ns() < end && n < 40 && (fast || core_tape_loading()));
        publish();
        return true;
    }
    if (g.threaded && listening) {
        if (ready >= TARGET)
            return did;
    } else if (g.threaded) {
        /* no sound device: keep time by the clock instead */
        if (now < g.next_frame)
            return did;
        g.next_frame = (now - g.next_frame > 200000000ll ? now : g.next_frame) + FRAME_NS;
    }
    run_frame(true);
    keep_moment();
    publish();
    return true;
}

void
emu_tick(void)
{
    step();
}

static void *
thread(void *arg)
{
    (void)arg;
    while (!atomic_load(&g.quit))
        if (!step())
            usleep(1000);
        else if (g.fast)
            usleep(200); /* let the app in */
    return NULL;
}

bool
emu_start(char const *tmp_dir, void (*log)(char const *fmt, ...), bool threaded)
{
    g.log = log;
    g.threaded = threaded;
    g.input.extended_key = -1;
    g.tapped_extended = -1;
    atomic_store(&g.quit, false);
    core_init(tmp_dir, core_log);
    g.kept = malloc((size_t)KEPT * CORE_SNAPSHOT_MAX);
    g.kept_next = g.kept_count = g.since_kept = 0;
    g.going_back = false;
    g.rewind = false;
    if (!g.kept)
        log("rewind: not enough memory, switched off");
    publish();
    if (!threaded)
        return true;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 4u << 20);
    int rc = pthread_create(&g.thread, &attr, thread, NULL);
    pthread_attr_destroy(&attr);
    if (rc != 0)
        g.threaded = false;
    return rc == 0;
}

void
emu_stop(void)
{
    atomic_store(&g.quit, true);
    if (g.threaded)
        pthread_join(g.thread, NULL);
    g.threaded = false;
    free(g.kept);
    g.kept = NULL;
}

void
emu_set_input(struct core_input const *in)
{
    LOCKED(g.tapped_keys |= in->keys & ~g.input.keys; g.tapped_joy |= in->joy & ~g.input.joy;
           if (in->extended_key >= 0 && in->extended_key != g.input.extended_key) g.tapped_extended = in->extended_key;
           g.input = *in);
}

void emu_reset(int model) { LOCKED(g.want_model = model); }
void
emu_load(char const *path, int model)
{
    LOCKED(snprintf(g.want_load, sizeof(g.want_load), "%s", path); g.want_load_model = model);
}
void
emu_state(char const *path, bool want_load)
{
    LOCKED(snprintf(g.state_path, sizeof(g.state_path), "%s", path); g.want_state = want_load ? 2 : 1);
}

void
emu_cheat(int slot, bool on, struct emu_poke const *pokes, int count)
{
    if (slot < 0 || slot >= EMU_TRAINERS)
        return;
    if (count > EMU_TRAINER_POKES)
        count = EMU_TRAINER_POKES;
    pthread_mutex_lock(&g.lock);
    if (!g.cheat[slot].on) {
        memcpy(g.cheat[slot].poke, pokes, (size_t)count * sizeof(*pokes));
        g.cheat[slot].count = count;
    }
    g.cheat[slot].want = on;
    pthread_mutex_unlock(&g.lock);
}

void emu_pause(bool paused) { LOCKED(g.paused = paused); }
void emu_tape_toggle(void) { LOCKED(g.want_tape = true); }
void emu_fast_forward(bool on) { LOCKED(g.fast = on); }
void emu_rewind(bool on) { LOCKED(g.rewind = on); }
void emu_classic_loading(bool on) { LOCKED(g.classic_changed |= g.classic != on; g.classic = on); }
void emu_status(struct emu_status *out) { LOCKED(*out = g.status); }
void emu_picture(uint32_t *out) { LOCKED(memcpy(out, g.picture, sizeof(g.picture))); }

void
emu_audio_pull(int16_t *lr, size_t frames)
{
    pthread_mutex_lock(&g.lock);
    g.last_pull = now_ns();
    size_t have = g.head - g.tail;
    size_t n = have < frames ? have : frames;
    for (size_t i = 0; i < n; i++, g.tail++) {
        lr[i * 2] = g.ring[(g.tail % RING) * 2];
        lr[i * 2 + 1] = g.ring[(g.tail % RING) * 2 + 1];
    }
    if (n < frames) {
        memset(lr + n * 2, 0, (frames - n) * 2 * sizeof(int16_t));
        if (!g.paused && !g.fast && !g.status.rewinding)
            g.status.underruns++;
    }
    pthread_mutex_unlock(&g.lock);
}
