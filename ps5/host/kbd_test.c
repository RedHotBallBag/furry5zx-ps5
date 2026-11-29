/*
 * Desktop test of the keyboard reader against a pretend console.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "../kbd/kbd_ps5.c"

#include <stdio.h>
#include <stdlib.h>

static atomic_int step; /* what the pretend keyboard on port 1 is doing */

int sceSysmoduleLoadModule(uint16_t id) { return id == SYSMODULE_KEYBOARD ? 0 : -1; }
int sceUserServiceGetInitialUser(int32_t *u) { *u = 1; return 0; }
int sceKeyboardInit(void) { return 0; }
int sceKeyboardOpen(int32_t user, int32_t type, int32_t index, void const *p) { return 100 + index; }

static void
fill(uint8_t *r, uint64_t stamp, bool connected, uint32_t mods, uint16_t key)
{
    memset(r, 0, RECORD);
    memcpy(r, &stamp, 8);
    r[16] = connected;
    memcpy(r + 28, &mods, 4);
    memcpy(r + 32, &key, 2);
}

/* port 0 is connected and idle; port 1 types, then is unplugged */
int
sceKeyboardReadState(int32_t h, void *data)
{
    int s = atomic_load(&step);
    if (h == 100)
        fill(data, 5, true, 0, 0);
    else
        fill(data, 100 + (uint64_t)s, s != 4, s == 2 ? 0x02 : 0, s == 1 ? 0x04 : s == 2 ? 0x05 : 0);
    return 0;
}
/* hands the same short history out on every call, which must not repeat any key press */
int
sceKeyboardRead(int32_t h, void *data, int32_t max)
{
    int s = atomic_load(&step);
    if (h != 101 || s < 2 || s > 3)
        return 0;
    fill(data, 101, true, 0, 0x04);
    fill((uint8_t *)data + RECORD, 100 + (uint64_t)s, true, s == 2 ? 0x02 : 0, s == 2 ? 0x05 : 0);
    return 2;
}

static void quiet(char const *fmt, ...) {}

#define CHECK(x) do { if (!(x)) { printf("[test] keyboard: FAILED line %d: %s\n", __LINE__, #x); return 1; } } while (0)

static void
settle(int s, struct kbd_snapshot *out)
{
    atomic_store(&step, s);
    usleep(120 * 1000);
    kbd_snapshot(out);
}

int
main(void)
{
    struct kbd_snapshot s;
    kbd_start(quiet);
    settle(0, &s);
    CHECK(s.available && s.connected && s.key_count == 0 && s.press_serial == 0);
    settle(1, &s);
    CHECK(s.key_count == 1 && s.keys[0] == 0x04 && s.press_serial == 1);
    settle(2, &s);
    CHECK(s.key_count == 1 && s.keys[0] == 0x05 && s.modifiers == 0x02 && s.press_serial == 3);
    settle(3, &s);
    CHECK(s.key_count == 0 && s.modifiers == 0 && s.press_serial == 3);
    settle(4, &s);
    CHECK(s.connected && s.key_count == 0); /* the idle port is still there */
    kbd_stop();
    printf("[test] keyboard reader: ok\n");
    return 0;
}
