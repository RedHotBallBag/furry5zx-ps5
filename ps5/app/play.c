/*
 * What belongs to a game while it runs: its controller buttons, the on-screen Spectrum keyboard,
 * save states and screenshots.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "app_int.h"
#include "png.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* ------------------------------------------------------- the game's name */

/* "…/Bomb Jack [617 m48].tzx.zip" -> "Bomb Jack [617 m48]": names its states, buttons and shots. */
void
play_set_game(struct app *a, char const *path, uint32_t id)
{
    char const *base = strrchr(path, '/');
    snprintf(a->game_key, sizeof(a->game_key), "%s", base ? base + 1 : path);
    for (int pass = 0; pass < 2; pass++) {
        char *dot = strrchr(a->game_key, '.');
        if (!dot || dot == a->game_key || strlen(dot) > 5 || (pass && strchr(dot, ' ')))
            break;
        bool zipped = !strcmp(dot, ".zip") || !strcmp(dot, ".gz") || !strcmp(dot, ".ZIP");
        *dot = 0;
        if (!zipped)
            break;
    }
    a->game_id = id;
    if (!id && a->db) {
        int i = db_match(a->db, a->game_key);
        if (i >= 0)
            a->game_id = db_get(a->db, i)->number;
    }
    a->slot = 0;
    memset(a->cheat_on, 0, sizeof(a->cheat_on));
    play_buttons_load(a);
}

/* ------------------------------------------------------- the pad buttons */

static char const *const pad_names[PB_COUNT] = {"D-pad up", "D-pad down", "D-pad left", "D-pad right", "Cross",
                                                "Square", "Triangle", "Circle", "L1", "R1"};
static uint32_t const pad_bits[PB_COUNT] = {PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_CROSS,
                                            PAD_SQUARE, PAD_TRIANGLE, PAD_CIRCLE, PAD_L1, PAD_R1};

char const *
play_key_name(int key)
{
    static char one[2];
    if (key == CK_SPACE) return "SPACE";
    if (key == CK_ENTER) return "ENTER";
    if (key == CK_CAPS) return "CAPS SHIFT";
    if (key == CK_SYMBOL) return "SYMBOL SHIFT";
    one[0] = (char)(key < CK_A ? '0' + key : 'A' + key - CK_A);
    return one;
}

static char const *
target_name(int target)
{
    static char const *const fixed[PT_KEYS] = {"Nothing", "Joystick up", "Joystick down", "Joystick left",
                                               "Joystick right", "Joystick fire"};
    if (target < PT_KEYS)
        return fixed[target];
    static char name[24];
    snprintf(name, sizeof(name), "Key %s", play_key_name(target - PT_KEYS));
    return name;
}

static void
buttons_preset(struct padmap *m, int preset)
{
    static uint8_t const joy[PB_COUNT] = {PT_UP, PT_DOWN, PT_LEFT, PT_RIGHT, PT_FIRE, PT_KEYS + CK_SPACE,
                                          PT_KEYS + CK_ENTER, PT_KEYS + CK_0, PT_KEYS + CK_1, PT_KEYS + CK_2};
    memcpy(m->target, joy, sizeof(joy));
    if (preset == 1) { /* Q A O P and SPACE */
        static uint8_t const keys[5] = {PT_KEYS + CK_Q, PT_KEYS + CK_A, PT_KEYS + CK_O, PT_KEYS + CK_P, PT_KEYS + CK_SPACE};
        memcpy(m->target, keys, sizeof(keys));
        m->target[PB_SQUARE] = PT_KEYS + CK_M;
    } else if (preset == 2) { /* the cursor keys 7 6 5 8, and 0 */
        static uint8_t const keys[5] = {PT_KEYS + CK_7, PT_KEYS + CK_6, PT_KEYS + CK_5, PT_KEYS + CK_8, PT_KEYS + CK_0};
        memcpy(m->target, keys, sizeof(keys));
    }
}

static void
buttons_path(struct app const *a, char *out, size_t cap)
{
    snprintf(out, cap, "%s/config/pad-%s.txt", a->env.data_dir, a->game_key);
}

void
play_buttons_load(struct app *a)
{
    char path[700];
    buttons_preset(&a->map, 0);
    a->map.joystick = (uint8_t)a->set.joystick;
    a->preset = 0;
    buttons_path(a, path, sizeof(path));
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    int v[PB_COUNT + 1], n = 0;
    while (n <= PB_COUNT && fscanf(f, "%d", &v[n]) == 1)
        n++;
    fclose(f);
    if (n != PB_COUNT + 1)
        return;
    for (int i = 0; i < PB_COUNT; i++)
        if (v[i] >= 0 && v[i] < PT_COUNT)
            a->map.target[i] = (uint8_t)v[i];
    if (v[PB_COUNT] >= 0 && v[PB_COUNT] < CJ_COUNT)
        a->map.joystick = (uint8_t)v[PB_COUNT];
}

void
play_buttons_save(struct app *a)
{
    char path[700];
    buttons_path(a, path, sizeof(path));
    FILE *f = fopen(path, "w");
    if (!f)
        return;
    for (int i = 0; i < PB_COUNT; i++)
        fprintf(f, "%d ", a->map.target[i]);
    fprintf(f, "%d\n", a->map.joystick);
    fclose(f);
}

void
play_pad(struct app *a, uint32_t held, struct core_input *ci)
{
    for (int i = 0; i < PB_COUNT; i++) {
        if (!(held & pad_bits[i]))
            continue;
        int t = a->map.target[i];
        if (t >= PT_KEYS)
            ci->keys |= CK_BIT(t - PT_KEYS);
        else if (t == PT_UP) ci->joy |= CJ_UP;
        else if (t == PT_DOWN) ci->joy |= CJ_DOWN;
        else if (t == PT_LEFT) ci->joy |= CJ_LEFT;
        else if (t == PT_RIGHT) ci->joy |= CJ_RIGHT;
        else if (t == PT_FIRE) ci->joy |= CJ_FIRE;
    }
    ci->joy_type = (enum core_joystick)a->map.joystick;
}

#define BUTTON_ROWS (PB_COUNT + 3) /* the buttons, joystick type, preset, done */

void
play_buttons_input(struct app *a, struct nav const *n)
{
    int row = a->sub_row, dir = n->right ? 1 : n->left ? -1 : 0;
    if (n->up) a->sub_row = (row + BUTTON_ROWS - 1) % BUTTON_ROWS;
    if (n->down) a->sub_row = (row + 1) % BUTTON_ROWS;
    if (n->page_up) dir = -10; /* L2 and R2 jump through the keys */
    if (n->page_down) dir = 10;
    if (dir && row < PB_COUNT) {
        a->map.target[row] = (uint8_t)((a->map.target[row] + dir + PT_COUNT) % PT_COUNT);
        play_buttons_save(a);
    } else if ((dir || n->ok) && row == PB_COUNT) {
        a->map.joystick = (uint8_t)((a->map.joystick + (dir < 0 ? -1 : 1) + CJ_COUNT) % CJ_COUNT);
        play_buttons_save(a);
    } else if ((dir || n->ok) && row == PB_COUNT + 1) {
        a->preset = (a->preset + (dir < 0 ? -1 : 1) + 3) % 3;
        buttons_preset(&a->map, a->preset);
        play_buttons_save(a);
    } else if (n->ok && row == PB_COUNT + 2) {
        app_go(a, SC_MENU);
    }
    if (n->back || n->menu)
        app_go(a, SC_MENU);
}

void
play_buttons_draw(struct app *a, struct vkr *r)
{
    static char const *const presets[3] = {"Joystick", "Q A O P", "Cursor keys"};
    char name[400];
    vkr_rect(r, 0, 0, VKR_W, VKR_H, VKR_RGBA(4, 4, 10, 190));
    vkr_rrect(r, 460, 50, 1000, 980, 22, PANEL);
    ui_stripes(r, 1270, 50, 30, 80);
    vkr_text(r, VKR_SANS_BOLD, 44, 505, 78, WHITE, "Controller buttons");
    ui_fit(r, VKR_SANS, 24, 900, a->game_key, name, sizeof(name));
    vkr_text(r, VKR_SANS, 24, 508, 142, DIM, name);
    for (int i = 0; i < BUTTON_ROWS; i++) {
        float y = 196.0f + (float)i * 59.0f;
        bool on = i == a->sub_row;
        if (on)
            vkr_rrect(r, 488, y - 8, 944, 52, 10, ACCENT);
        uint32_t c = on ? INK_DARK : WHITE;
        char const *label = i < PB_COUNT ? pad_names[i] : i == PB_COUNT ? "Joystick type" : i == PB_COUNT + 1 ? "Start from a set" : "Done";
        char const *value = i < PB_COUNT ? target_name(a->map.target[i])
                            : i == PB_COUNT ? app_joystick_name(a->map.joystick)
                            : i == PB_COUNT + 1 ? presets[a->preset] : "";
        vkr_text(r, on ? VKR_SANS_BOLD : VKR_SANS, 29, 510, y, c, label);
        ui_text_right(r, VKR_SANS, 28, 1408, y + 1, on ? c : DIM, value);
    }
    vkr_text(r, VKR_SANS, 22, 508, 982, DIM, "Left and Right change (L2 and R2 jump ten). Saved for this game.");
}

/* ------------------------------------------------- the on-screen keyboard */

/* the Spectrum's own layout, with what SYMBOL SHIFT gives on each key */
static struct { uint8_t key; char const *label, *symbol; } const osk[4][10] = {
    {{CK_1, "1", "!"}, {CK_2, "2", "@"}, {CK_3, "3", "#"}, {CK_4, "4", "$"}, {CK_5, "5", "%"},
     {CK_6, "6", "&"}, {CK_7, "7", "'"}, {CK_8, "8", "("}, {CK_9, "9", ")"}, {CK_0, "0", "_"}},
    {{CK_Q, "Q", "<="}, {CK_W, "W", "<>"}, {CK_E, "E", ">="}, {CK_R, "R", "<"}, {CK_T, "T", ">"},
     {CK_Y, "Y", "AND"}, {CK_U, "U", "OR"}, {CK_I, "I", "AT"}, {CK_O, "O", ";"}, {CK_P, "P", "\""}},
    {{CK_A, "A", "STOP"}, {CK_S, "S", "NOT"}, {CK_D, "D", "STEP"}, {CK_F, "F", "TO"}, {CK_G, "G", "THEN"},
     {CK_H, "H", "^"}, {CK_J, "J", "-"}, {CK_K, "K", "+"}, {CK_L, "L", "="}, {CK_ENTER, "ENTER", ""}},
    {{CK_CAPS, "CAPS", ""}, {CK_Z, "Z", ":"}, {CK_X, "X", "\xc2\xa3"}, {CK_C, "C", "?"}, {CK_V, "V", "/"},
     {CK_B, "B", "*"}, {CK_N, "N", ","}, {CK_M, "M", "."}, {CK_SYMBOL, "SYMB", ""}, {CK_SPACE, "SPACE", ""}},
};

void
play_osk_toggle(struct app *a)
{
    a->osk = !a->osk;
    a->osk_latched = 0;
    a->osk_down = false;
}

/* The pad types on it: Cross presses, Square and Triangle hold the shifts, Circle puts it away. */
void
play_osk_input(struct app *a, uint32_t pressed, uint32_t held, struct core_input *ci)
{
    if (pressed & PAD_UP) a->osk_row = (a->osk_row + 3) % 4;
    if (pressed & PAD_DOWN) a->osk_row = (a->osk_row + 1) % 4;
    if (pressed & PAD_LEFT) a->osk_col = (a->osk_col + 9) % 10;
    if (pressed & PAD_RIGHT) a->osk_col = (a->osk_col + 1) % 10;
    if (pressed & PAD_SQUARE) a->osk_latched ^= CK_BIT(CK_CAPS);
    if (pressed & PAD_TRIANGLE) a->osk_latched ^= CK_BIT(CK_SYMBOL);
    int key = osk[a->osk_row][a->osk_col].key;
    bool shift = key == CK_CAPS || key == CK_SYMBOL;
    if (pressed & PAD_CROSS) {
        if (shift) {
            a->osk_latched ^= CK_BIT(key);
        } else {
            a->osk_down = true;
            a->osk_key = key;
        }
    }
    if (a->osk_down) {
        ci->keys |= CK_BIT(a->osk_key) | a->osk_latched;
        if (!(held & PAD_CROSS)) { /* the shifts last for one key */
            a->osk_down = false;
            a->osk_latched = 0;
        }
    }
    if (pressed & PAD_CIRCLE)
        play_osk_toggle(a);
}

void
play_osk_draw(struct app *a, struct vkr *r)
{
    float const x0 = 360.0f, y0 = 700.0f, kw = 120.0f, kh = 74.0f;
    vkr_rrect(r, x0 - 24, y0 - 20, kw * 10 + 48, kh * 4 + 84, 20, VKR_RGBA(10, 10, 16, 235));
    ui_stripes(r, x0 + kw * 10 - 150, y0 + kh * 4 + 6, 18, 44);
    for (int row = 0; row < 4; row++)
        for (int col = 0; col < 10; col++) {
            float x = x0 + (float)col * kw + (float)(row == 1 ? 0 : 0), y = y0 + (float)row * kh;
            int key = osk[row][col].key;
            bool on = row == a->osk_row && col == a->osk_col;
            bool held = (a->osk_latched & CK_BIT(key)) || (a->osk_down && a->osk_key == key);
            vkr_rrect(r, x + 4, y + 4, kw - 8, kh - 8, 10, on ? ACCENT : held ? GOOD : VKR_RGB(62, 66, 82));
            uint32_t c = on || held ? INK_DARK : WHITE;
            char const *label = osk[row][col].label;
            vkr_text(r, VKR_SANS_BOLD, strlen(label) > 1 ? 22.0f : 32.0f, x + 16,
                     y + (strlen(label) > 1 ? 24.0f : 18.0f), c, label);
            ui_text_right(r, VKR_SANS_BOLD, 20, x + kw - 14, y + 12, on || held ? INK_DARK : VKR_RGB(250, 120, 110),
                          osk[row][col].symbol);
        }
    vkr_text(r, VKR_SANS, 21, x0, y0 + kh * 4 + 20, DIM,
             "Cross: press     Square: CAPS SHIFT     Triangle: SYMBOL SHIFT     Circle: close");
}

/* ------------------------------------------------- states and screenshots */

#define THUMB_W (CORE_W / 2)
#define THUMB_H (CORE_H / 2)

static void
state_path(struct app const *a, int slot, char const *ext, char *out, size_t cap)
{
    snprintf(out, cap, "%s/states/%s.%d.%s", a->env.data_dir, a->game_key, slot + 1, ext);
}

static void
thumb_save(struct app *a, int slot)
{
    static uint32_t full[CORE_W * CORE_H], small[THUMB_W * THUMB_H];
    char path[700];
    emu_picture(full);
    for (int y = 0; y < THUMB_H; y++)
        for (int x = 0; x < THUMB_W; x++)
            small[y * THUMB_W + x] = full[(y * 2) * CORE_W + x * 2];
    state_path(a, slot, "pic", path, sizeof(path));
    FILE *f = fopen(path, "wb");
    if (f) {
        fwrite(small, sizeof(small), 1, f);
        fclose(f);
    }
}

void
play_state(struct app *a, bool load)
{
    char path[700];
    struct stat st;
    state_path(a, a->slot, "state", path, sizeof(path));
    if (load && stat(path, &st)) {
        char text[60];
        snprintf(text, sizeof(text), "Slot %d is empty", a->slot + 1);
        app_toast(a, text);
        return;
    }
    if (!load)
        thumb_save(a, a->slot);
    emu_state(path, load);
}

void
play_screenshot(struct app *a)
{
    static uint32_t picture[CORE_W * CORE_H];
    char path[700], text[80];
    struct stat st;
    int n = 1;
    do
        snprintf(path, sizeof(path), "%s/screenshots/%s %03d.png", a->env.data_dir, a->game_key, n++);
    while (n < 1000 && !stat(path, &st));
    emu_picture(picture);
    bool ok = png_write(path, picture, CORE_W, CORE_H, 3);
    a->env.log("screenshot %s -> %d", path, ok);
    snprintf(text, sizeof(text), ok ? "Screenshot %d saved" : "The screenshot could not be saved", n - 1);
    app_toast(a, text);
}

void
play_states_open(struct app *a, bool load)
{
    a->states_load = load;
    a->thumbs_stale = true;
    app_go(a, SC_STATES);
}

void
play_states_input(struct app *a, struct nav const *n)
{
    if (n->left || n->up) a->slot = (a->slot + SLOTS - 1) % SLOTS;
    if (n->right || n->down) a->slot = (a->slot + 1) % SLOTS;
    if (n->back || n->menu) {
        app_go(a, SC_MENU);
        return;
    }
    if (n->ok) {
        play_state(a, a->states_load);
        app_go(a, SC_PLAY);
    }
}

void
play_states_draw(struct app *a, struct vkr *r)
{
    static uint32_t pixels[THUMB_W * THUMB_H];
    char path[700], text[80], name[400];
    if (a->thumbs_stale) {
        a->thumbs_stale = false;
        for (int i = 0; i < SLOTS; i++) {
            state_path(a, i, "pic", path, sizeof(path));
            FILE *f = fopen(path, "rb");
            a->slot_used[i] = false;
            if (!f)
                continue;
            bool ok = fread(pixels, sizeof(pixels), 1, f) == 1;
            fclose(f);
            struct stat st;
            state_path(a, i, "state", path, sizeof(path));
            if (!ok || stat(path, &st))
                continue;
            if (a->thumb[i] <= 0)
                a->thumb[i] = vkr_image_create(r, THUMB_W, THUMB_H, pixels);
            else
                vkr_image_update(r, a->thumb[i], pixels);
            a->slot_used[i] = a->thumb[i] > 0;
        }
    }
    vkr_rect(r, 0, 0, VKR_W, VKR_H, VKR_RGBA(4, 4, 10, 190));
    vkr_rrect(r, 60, 280, 1800, 500, 22, PANEL);
    ui_stripes(r, 1670, 280, 30, 80);
    vkr_text(r, VKR_SANS_BOLD, 44, 105, 310, WHITE, a->states_load ? "Load a saved state" : "Save the game here");
    ui_fit(r, VKR_SANS, 24, 1500, a->game_key, name, sizeof(name));
    vkr_text(r, VKR_SANS, 24, 108, 374, DIM, name);
    for (int i = 0; i < SLOTS; i++) {
        float x = 108.0f + (float)i * 346.0f, y = 440.0f;
        if (i == a->slot)
            vkr_rrect(r, x - 10, y - 10, 340, 310, 14, ACCENT);
        vkr_rect(r, x, y, 320, 253, VKR_RGB(0, 0, 0));
        if (a->slot_used[i])
            vkr_image(r, a->thumb[i], x, y, 320, 253, 0.0f, VKR_RGB(255, 255, 255));
        else
            ui_text_centre(r, VKR_SANS, 26, x + 160, y + 110, FAINT, "empty");
        snprintf(text, sizeof(text), "Slot %d", i + 1);
        ui_text_centre(r, VKR_SANS_BOLD, 26, x + 160, y + 260, i == a->slot ? INK_DARK : WHITE, text);
    }
    vkr_text(r, VKR_SANS, 22, 108, 746, DIM,
             "Enter / Cross: choose     Esc / Circle: back     While playing: F2 saves and F3 loads the chosen slot");
}
