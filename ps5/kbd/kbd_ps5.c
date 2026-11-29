/*
 * The PS5 USB keyboard. The title imports libSceKeyboard and loads it by its system module id,
 * which fills the imports in (confirmed on firmware 13.60, test build 02).
 *
 * The module id and the 96-byte record follow the public work in prospero-win (mpereiraesaa),
 * ps5-native-gamepad-input-research (BlackBearReloaded) and PS5SX2 (Swordpdf).
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "kbd.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stddef.h>
#include <string.h>
#include <unistd.h>

int sceSysmoduleLoadModule(uint16_t id);
int sceUserServiceGetInitialUser(int32_t *user_id);
int sceKeyboardInit(void);
int sceKeyboardOpen(int32_t user, int32_t type, int32_t index, void const *param);
int sceKeyboardReadState(int32_t handle, void *data);
int sceKeyboardRead(int32_t handle, void *data, int32_t max);

#define SYSMODULE_KEYBOARD 0x0106
#define PORTS 2 /* the console opens two and refuses the rest */
#define RECORD 96

static struct {
    pthread_mutex_t lock;
    struct kbd_snapshot snap;
    void (*log)(char const *fmt, ...);
    atomic_bool stop;
    int handle[PORTS];
    struct {
        bool connected;
        uint64_t newest; /* timestamp of the newest record handled */
        uint16_t keys[KBD_MAX_KEYS];
        int count;
        uint8_t mods;
    } port[PORTS];
    unsigned errors;
} g = {.lock = PTHREAD_MUTEX_INITIALIZER};

/* Held keys are those of every connected port together; a receiver may show up on both. Lock held. */
static void
combine(void)
{
    struct kbd_snapshot *s = &g.snap;
    s->connected = false;
    s->modifiers = 0;
    s->key_count = 0;
    for (int i = 0; i < PORTS; i++) {
        if (!g.port[i].connected)
            continue;
        s->connected = true;
        s->modifiers |= g.port[i].mods;
        for (int k = 0; k < g.port[i].count && s->key_count < KBD_MAX_KEYS; k++)
            s->keys[s->key_count++] = g.port[i].keys[k];
    }
}

static void
push_press(uint16_t usage, uint8_t mods)
{
    g.snap.press_usage[g.snap.press_serial % KBD_PRESSES] = usage;
    g.snap.press_mods[g.snap.press_serial % KBD_PRESSES] = mods;
    g.snap.press_serial++;
}

static void
record(int i, uint8_t const *r)
{
    bool connected = r[16] != 0, intercepted = r[8] != 0;
    uint32_t mods32 = 0;
    uint16_t keys[KBD_MAX_KEYS];
    int count = 0;
    if (connected != g.port[i].connected)
        g.log("keyboard port %d %s", i, connected ? "connected" : "disconnected");
    if (connected && !intercepted) { /* while the system holds the input, no key is down for us */
        memcpy(&mods32, r + 28, 4);
        for (int k = 0; k < 16; k++) {
            uint16_t usage;
            memcpy(&usage, r + 32 + k * 2, 2);
            if (usage >= 4 && usage < 0xe0) /* 1-3 are roll-over errors */
                keys[count++] = usage;
        }
    }
    uint8_t mods = (uint8_t)mods32;
    pthread_mutex_lock(&g.lock);
    for (int k = 0; k < count; k++) {
        bool had = false;
        for (int j = 0; j < g.port[i].count; j++)
            had |= g.port[i].keys[j] == keys[k];
        if (!had)
            push_press(keys[k], mods);
    }
    for (int bit = 0; bit < 8; bit++)
        if ((mods & (1u << bit)) && !(g.port[i].mods & (1u << bit)))
            push_press((uint16_t)(0xe0 + bit), mods);
    g.port[i].connected = connected;
    g.port[i].mods = mods;
    g.port[i].count = count;
    memcpy(g.port[i].keys, keys, sizeof(uint16_t) * (size_t)count);
    combine();
    pthread_mutex_unlock(&g.lock);
}

static void
read_ports(void)
{
    static uint8_t buf[16 * 160]; /* 16 records, with room for a firmware that makes them larger */
    for (int i = 0; i < PORTS; i++) {
        if (g.handle[i] < 0)
            continue;
        /* Queued records first, so a tap shorter than the poll is not lost; the current state otherwise. */
        memset(buf, 0, sizeof(buf));
        int n = sceKeyboardRead(g.handle[i], buf, 16);
        if (n <= 0 || n > 16) {
            if (n != 0 && g.errors++ < 8)
                g.log("sceKeyboardRead port %d -> %x", i, (unsigned)n);
            memset(buf, 0, sizeof(buf));
            int rc = sceKeyboardReadState(g.handle[i], buf);
            if (rc != 0) {
                if (g.errors++ < 8)
                    g.log("sceKeyboardReadState port %d -> %x", i, (unsigned)rc);
                continue;
            }
            n = 1;
        }
        for (int s = 0; s < n; s++) {
            uint8_t const *r = buf + (size_t)s * RECORD;
            uint64_t stamp;
            memcpy(&stamp, r, 8);
            if (r[16] && stamp < g.port[i].newest) /* history handed out again */
                continue;
            record(i, r);
            g.port[i].newest = r[16] ? stamp : 0;
        }
    }
}

static void *
thread(void *arg)
{
    (void)arg;
    int32_t user = -1;
    int rc = sceSysmoduleLoadModule(SYSMODULE_KEYBOARD);
    g.log("keyboard module -> %x", (unsigned)rc);
    if (rc != 0)
        return NULL;
    sceUserServiceGetInitialUser(&user);
    rc = sceKeyboardInit();
    g.log("sceKeyboardInit -> %x", (unsigned)rc);
    bool any = false;
    for (int i = 0; i < PORTS; i++) {
        uint8_t param[16] = {0};
        g.handle[i] = sceKeyboardOpen(user, 0, i, param);
        g.log("sceKeyboardOpen port %d -> %x", i, (unsigned)g.handle[i]);
        any |= g.handle[i] >= 0;
    }
    pthread_mutex_lock(&g.lock);
    g.snap.available = any;
    pthread_mutex_unlock(&g.lock);
    while (any && !atomic_load(&g.stop)) {
        read_ports();
        usleep(4000);
    }
    return NULL;
}

void
kbd_start(void (*log)(char const *fmt, ...))
{
    pthread_t t;
    g.log = log;
    for (int i = 0; i < PORTS; i++)
        g.handle[i] = -1;
    if (pthread_create(&t, NULL, thread, NULL) == 0)
        pthread_detach(t);
    else
        log("could not start the keyboard thread");
}

void
kbd_snapshot(struct kbd_snapshot *out)
{
    pthread_mutex_lock(&g.lock);
    *out = g.snap;
    pthread_mutex_unlock(&g.lock);
}

void kbd_stop(void) { atomic_store(&g.stop, true); }
