/*
 * The USB keyboard. A thread reads it; the app only looks at snapshots.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define KBD_MAX_KEYS 16
#define KBD_PRESSES 32

struct kbd_snapshot {
    bool available;         /* the console's keyboard library opened */
    bool connected;         /* a keyboard is plugged in */
    uint8_t modifiers;      /* USB boot report bits: LCtrl 0x01 ... RGui 0x80 */
    uint16_t keys[KBD_MAX_KEYS]; /* HID usages held now, modifiers not included */
    int key_count;
    /* every key pressed down since the start, in order; the app keeps its own read position */
    uint32_t press_serial;
    uint16_t press_usage[KBD_PRESSES];
    uint8_t press_mods[KBD_PRESSES];
};

void kbd_start(void (*log)(char const *fmt, ...));
void kbd_snapshot(struct kbd_snapshot *out);
void kbd_stop(void);
