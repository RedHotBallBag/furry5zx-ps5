/*
 * USB HID usages to UK keyboard characters, and from there to the Spectrum's keys.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include "../../core/core.h"
#include "../kbd/kbd.h"

#define MOD_CTRL 0x11
#define MOD_SHIFT 0x22
#define MOD_ALT 0x44

enum arrow_mode {
    ARROWS_AUTO,     /* cursor keys in BASIC, joystick in games */
    ARROWS_CURSOR,
    ARROWS_JOYSTICK,
    ARROWS_COUNT
};

/* The character a UK keyboard types (0 for keys that type nothing). Pound is 0xa3, not is 0xac. */
unsigned keymap_uk_char(uint16_t usage, uint8_t modifiers);

/*
 * Fills keys, joystick bits and the extended-mode key from what is held on the keyboard.
 * `use_arrows_as_joystick` is the arrow mode already decided. `pressed_with` holds, for each usage,
 * the modifiers that were down when that key went down (NULL: use `modifiers`).
 */
void keymap_spectrum(uint16_t const *usages, int count, uint8_t modifiers, uint8_t const *pressed_with,
                     bool use_arrows_as_joystick, struct core_input *out);
