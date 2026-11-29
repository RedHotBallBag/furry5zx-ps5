/*
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "keymap.h"

#include <stddef.h>

unsigned
keymap_uk_char(uint16_t u, uint8_t mods)
{
    int shift = (mods & MOD_SHIFT) != 0;
    if (u >= 0x04 && u <= 0x1d)
        return (unsigned)((shift ? 'A' : 'a') + (u - 0x04));
    if (u >= 0x1e && u <= 0x27) {
        static unsigned char const plain[] = "1234567890";
        static unsigned char const shifted[] = {'!', '"', 0xa3, '$', '%', '^', '&', '*', '(', ')'};
        return shift ? shifted[u - 0x1e] : plain[u - 0x1e];
    }
    switch (u) {
    case 0x2c: return ' ';
    case 0x2d: return shift ? '_' : '-';
    case 0x2e: return shift ? '+' : '=';
    case 0x2f: return shift ? '{' : '[';
    case 0x30: return shift ? '}' : ']';
    case 0x31: /* some keyboards send 0x31 for the UK # key */
    case 0x32: return shift ? '~' : '#';
    case 0x33: return shift ? ':' : ';';
    case 0x34: return shift ? '@' : '\'';
    case 0x35: return shift ? 0xac : '`';
    case 0x36: return shift ? '<' : ',';
    case 0x37: return shift ? '>' : '.';
    case 0x38: return shift ? '?' : '/';
    case 0x64: return shift ? '|' : '\\';
    case 0x54: return '/';
    case 0x55: return '*';
    case 0x56: return '-';
    case 0x57: return '+';
    case 0x63: return '.';
    }
    if (u >= 0x59 && u <= 0x62)
        return (unsigned)"1234567890"[u - 0x59];
    return 0;
}

/* symbols printed on the Spectrum's keys, reached with SYMBOL SHIFT */
static struct { unsigned c; uint8_t key; } const symbols[] = {
    {'!', CK_1}, {'@', CK_2}, {'#', CK_3}, {'$', CK_4}, {'%', CK_5}, {'&', CK_6}, {'\'', CK_7}, {'(', CK_8},
    {')', CK_9}, {'_', CK_0}, {'<', CK_R}, {'>', CK_T}, {';', CK_O}, {'"', CK_P}, {'^', CK_H}, {'-', CK_J},
    {'+', CK_K}, {'=', CK_L}, {':', CK_Z}, {0xa3, CK_X}, {'?', CK_C}, {'/', CK_V}, {'*', CK_B}, {',', CK_N},
    {'.', CK_M},
};
/* these live behind extended mode */
static struct { unsigned c; uint8_t key; } const extended[] = {
    {'[', CK_Y}, {']', CK_U}, {'~', CK_A}, {'|', CK_S}, {'\\', CK_D}, {'{', CK_F}, {'}', CK_G},
};

void
keymap_spectrum(uint16_t const *usages, int count, uint8_t mods, uint8_t const *pressed_with, bool arrows_joy,
                struct core_input *out)
{
    bool need_caps = false, symbol_typed = false;
    out->keys = 0;
    out->joy = 0;
    out->extended_key = -1;
    for (int i = 0; i < count; i++) {
        uint16_t u = usages[i];
        uint8_t with = pressed_with && u < 256 ? pressed_with[u] : mods;
        if (u == 0x28 || u == 0x58) {
            out->keys |= CK_BIT(CK_ENTER);
        } else if (u == 0x2c) {
            out->keys |= CK_BIT(CK_SPACE);
        } else if (u == 0x2a || u == 0x4c) { /* delete */
            out->keys |= CK_BIT(CK_0);
            need_caps = true;
        } else if (u == 0x39) { /* caps lock */
            out->keys |= CK_BIT(CK_2);
            need_caps = true;
        } else if (u >= 0x4f && u <= 0x52) { /* right, left, down, up */
            static unsigned const joy[4] = {CJ_RIGHT, CJ_LEFT, CJ_DOWN, CJ_UP};
            static uint8_t const cursor[4] = {CK_8, CK_5, CK_6, CK_7};
            if (arrows_joy) {
                out->joy |= joy[u - 0x4f];
            } else {
                out->keys |= CK_BIT(cursor[u - 0x4f]);
                need_caps = true;
            }
        } else if (u == 0x2b) { /* Tab fires */
            out->joy |= CJ_FIRE;
        } else if (u >= 0x04 && u <= 0x1d) {
            out->keys |= CK_BIT(CK_A + (u - 0x04));
        } else if (u >= 0x1e && u <= 0x27 && !(with & MOD_SHIFT)) {
            out->keys |= CK_BIT(u == 0x27 ? CK_0 : CK_1 + (u - 0x1e));
        } else if (u >= 0x59 && u <= 0x62) { /* keypad digits */
            out->keys |= CK_BIT(u == 0x62 ? CK_0 : CK_1 + (u - 0x59));
        } else {
            unsigned c = keymap_uk_char(u, with);
            for (size_t k = 0; c && k < sizeof(symbols) / sizeof(symbols[0]); k++)
                if (symbols[k].c == c) {
                    out->keys |= CK_BIT(symbols[k].key) | CK_BIT(CK_SYMBOL);
                    symbol_typed = true;
                }
            for (size_t k = 0; c && k < sizeof(extended) / sizeof(extended[0]); k++)
                if (extended[k].c == c) {
                    out->extended_key = extended[k].key;
                    symbol_typed = true;
                }
        }
    }
    if (mods & MOD_CTRL)
        out->keys |= CK_BIT(CK_SYMBOL);
    if (arrows_joy && (mods & MOD_ALT))
        out->joy |= CJ_FIRE;
    /* Shift used to type a symbol must not also arrive as CAPS SHIFT */
    if (need_caps || ((mods & MOD_SHIFT) && !symbol_typed))
        out->keys |= CK_BIT(CK_CAPS);
}
