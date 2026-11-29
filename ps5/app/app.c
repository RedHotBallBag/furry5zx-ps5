/*
 * Furry5ZX: the Spectrum on screen, its menu, the key guide, and each frame's input.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "app_int.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static char const *const menu_labels[MI_COUNT] = {
    [MI_RESUME] = "Resume",
    [MI_GAMES] = "Back to games",
    [MI_CAT_GAME] = "Saves and extras",
    [MI_CAT_TAPE] = "Machine and tape",
    [MI_CAT_CONTROLS] = "Controls",
    [MI_CAT_DISPLAY] = "Picture and start-up",
    [MI_IMPORT] = "Import games from USB",
    [MI_EXIT] = "Exit to PS5",
    [MI_SAVE] = "Save state",
    [MI_LOADSTATE] = "Load state",
    [MI_SHOT] = "Take a screenshot",
    [MI_EXTRAS] = "Instructions, maps, cheats",
    [MI_RESET] = "Reset",
    [MI_MACHINE] = "Machine",
    [MI_TAPE] = "Tape: play or stop",
    [MI_LOADING] = "Tape loading",
    [MI_JOYSTICK] = "Joystick",
    [MI_ARROWS] = "Arrow keys",
    [MI_BUTTONS] = "Controller buttons",
    [MI_OSK] = "On-screen keyboard",
    [MI_KEYS] = "Keyboard and pad guide",
    [MI_PICTURE] = "Picture",
    [MI_SIZE] = "Picture size",
    [MI_WELCOME] = "Welcome program at start",
};
/* what is inside each category */
static char const *const menu_notes[MI_COUNT] = {
    [MI_CAT_GAME] = "Save, load, screenshot, cheats, reset",
    [MI_CAT_TAPE] = "Which Spectrum, and the tape",
    [MI_CAT_CONTROLS] = "Joystick, keys, buttons, guide",
    [MI_CAT_DISPLAY] = "Screen look and welcome program",
};
#define PAGE_ROWS 8
static struct {
    char const *title;
    int opened_by, count;
    int item[PAGE_ROWS];
} const pages[MP_COUNT] = {
    [MP_MAIN] = {"Menu", MI_RESUME, 8,
                 {MI_RESUME, MI_GAMES, MI_CAT_GAME, MI_CAT_TAPE, MI_CAT_CONTROLS, MI_CAT_DISPLAY, MI_IMPORT, MI_EXIT}},
    [MP_GAME] = {"Saves and extras", MI_CAT_GAME, 5, {MI_SAVE, MI_LOADSTATE, MI_SHOT, MI_EXTRAS, MI_RESET}},
    [MP_TAPE] = {"Machine and tape", MI_CAT_TAPE, 3, {MI_MACHINE, MI_TAPE, MI_LOADING}},
    [MP_CONTROLS] = {"Controls", MI_CAT_CONTROLS, 5, {MI_JOYSTICK, MI_ARROWS, MI_BUTTONS, MI_OSK, MI_KEYS}},
    [MP_DISPLAY] = {"Picture and start-up", MI_CAT_DISPLAY, 3, {MI_PICTURE, MI_SIZE, MI_WELCOME}},
};

/* the Machine setting: 0 lets each game have the machine it was made for */
static int const choices[] = {0, 48, 128, 200, 300};
#define CHOICES ((int)(sizeof(choices) / sizeof(choices[0])))

static char const *
model_name(int model)
{
    switch (model) {
    case 16: return "16K";
    case 48: return "48K";
    case 128: return "128K";
    case 200: return "+2";
    case 210: return "+2A";
    case 300: return "+3";
    default: return "";
    }
}
static char const *const joy_names[CJ_COUNT] = {"Kempston", "Sinclair", "Cursor", "Q A O P M"};
static char const *const arrow_names[ARROWS_COUNT] = {"Automatic", "Cursor keys", "Joystick"};
static char const *const picture_names[] = {"Sharp pixels", "TV scanlines", "Smooth", "Curved television"};
#define PICTURES 4
static char const *const size_names[] = {"Full height", "Exact pixels"};

/* ------------------------------------------------------------- settings */

static int
clampi(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static void
settings_load(struct app *a)
{
    char path[320], key[32];
    int value;
    a->set = (struct settings){.model = 0, .joystick = CJ_KEMPSTON, .welcome = 1};
    snprintf(path, sizeof(path), "%s/config/settings.txt", a->env.data_dir);
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    while (fscanf(f, "%31s %d", key, &value) == 2) {
        /* (an older "model" line is left behind: it was never a deliberate choice) */
        if (!strcmp(key, "machine"))
            for (int i = 0; i < CHOICES; i++)
                if (choices[i] == value)
                    a->set.model = value;
        if (!strcmp(key, "joystick")) a->set.joystick = clampi(value, 0, CJ_COUNT - 1);
        if (!strcmp(key, "arrows")) a->set.arrows = clampi(value, 0, ARROWS_COUNT - 1);
        if (!strcmp(key, "picture")) a->set.picture = clampi(value, 0, PICTURES - 1);
        if (!strcmp(key, "size")) a->set.size = clampi(value, 0, 1);
        if (!strcmp(key, "classic")) a->set.classic = clampi(value, 0, 1);
        if (!strcmp(key, "tab")) a->set.tab = clampi(value, 0, 1);
        if (!strcmp(key, "view")) a->set.view = clampi(value, 0, 1);
        if (!strcmp(key, "welcome")) a->set.welcome = clampi(value, 0, 1);
        if (!strcmp(key, "filter")) a->set.filter = clampi(value, 0, FILTER_COUNT - 1);
        if (!strcmp(key, "sort")) a->set.sort = clampi(value, 0, DB_SORTS - 1);
    }
    fclose(f);
}

void
app_settings_save(struct app *a)
{
    char path[320], tmp[330];
    snprintf(path, sizeof(path), "%s/config/settings.txt", a->env.data_dir);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f) {
        a->env.log("settings: cannot write %s", tmp);
        return;
    }
    fprintf(f, "machine %d\njoystick %d\narrows %d\npicture %d\nsize %d\nclassic %d\ntab %d\nsort %d\nview %d\nwelcome %d\nfilter %d\n", a->set.model,
            a->set.joystick, a->set.arrows, a->set.picture, a->set.size, a->set.classic, a->set.tab, a->set.sort, a->set.view,
            a->set.welcome, a->set.filter);
    fclose(f);
    rename(tmp, path);
}

void
app_toast(struct app *a, char const *text)
{
    snprintf(a->toast, sizeof(a->toast), "%s", text);
    a->toast_until = a->now + 3.0;
}

/* ---------------------------------------------------------------- start */

static void
database_load(struct app *a)
{
    char path[320];
    snprintf(path, sizeof(path), "%s/db/zxdb.txt", a->env.asset_dir);
    a->db = db_load(path, &a->db_progress);
    __atomic_store_n(&a->db_done, true, __ATOMIC_RELEASE);
}

static void *
database_thread(void *arg)
{
    database_load(arg);
    return NULL;
}

struct app *
app_create(struct app_env const *env)
{
    static char const *const folders[] = {"roms", "downloads", "art", "config", "logs", "tmp", "states", "screenshots"};
    struct app *a = calloc(1, sizeof(*a));
    char path[320];
    if (!a)
        return NULL;
    a->env = *env;
    for (size_t i = 0; i < sizeof(folders) / sizeof(folders[0]); i++) {
        snprintf(path, sizeof(path), "%s/%s", env->data_dir, folders[i]);
        mkdir(path, 0777);
    }
    settings_load(a);
    a->picture_id = -1;
    a->screen = SC_BOOT;
    a->boot_started = -1.0;
    home_init(a);
    play_set_game(a, "basic", 0);
    snprintf(path, sizeof(path), "%s/tmp", env->data_dir);
    if (!emu_start(path, env->log, env->threaded)) {
        free(a);
        return NULL;
    }
    emu_classic_loading(a->set.classic);
    emu_reset(a->set.model ? a->set.model : 48);
    emu_pause(true);
    a->paused = true;
    snprintf(path, sizeof(path), "%s/art", env->data_dir);
    fetch_start(path, env->log, env->threaded);
    covers_start(env->log, env->threaded);
    pthread_t t;
    if (env->threaded && pthread_create(&t, NULL, database_thread, a) == 0)
        pthread_detach(t);
    else
        database_load(a);
    return a;
}

bool app_wants_exit(struct app const *a) { return a->exit; }
void app_audio_pull(struct app *a, int16_t *lr, size_t frames) { (void)a; emu_audio_pull(lr, frames); }

void
app_shutdown(struct app *a)
{
    app_settings_save(a);
    import_cancel();
    import_end();
    covers_stop();
    fetch_stop();
    emu_stop();
}

void
app_go(struct app *a, enum screen s)
{
    a->screen = s;
    if (s == SC_PLAY)
        a->hint_until = a->now + 5.0;
}

void
app_play(struct app *a, char const *path, char const *title, int model, uint32_t id)
{
    snprintf(a->loaded, sizeof(a->loaded), "%s", title);
    play_set_game(a, path, id);
    a->osk = false;
    a->at_welcome = false;
    emu_classic_loading(a->set.classic);
    if (a->set.model) /* a chosen machine wins over what the file asks for (a disk still gets a +3) */
        model = a->set.model;
    if (!model)
        emu_reset(48); /* the file's name decides from here, whatever ran last */
    emu_load(path, model);
    app_go(a, SC_PLAY);
}

void
app_open_menu(struct app *a)
{
    a->menu_from = a->screen;
    a->menu_page = MP_MAIN;
    a->menu_row = a->at_welcome && a->screen == SC_PLAY ? 1 : 0; /* after the welcome: Back to games */
    app_go(a, SC_MENU);
}

int
app_menu_item(struct app const *a)
{
    return pages[a->menu_page].item[a->menu_row];
}

char const *
app_joystick_name(int joystick)
{
    return joy_names[clampi(joystick, 0, CJ_COUNT - 1)];
}

int
app_machine(struct app const *a)
{
    return a->set.model ? a->set.model : a->running_model ? a->running_model : 48;
}

/* ---------------------------------------------------------------- menus */

static void
change(struct app *a, int item, int dir)
{
    switch (item) {
    case MI_MACHINE: {
        int i = 0;
        while (i < CHOICES - 1 && choices[i] != a->set.model)
            i++;
        a->set.model = choices[(i + dir + CHOICES) % CHOICES];
        a->running_model = a->set.model ? a->set.model : 48;
        emu_reset(a->running_model);
        a->loaded[0] = 0;
        break;
    }
    case MI_LOADING:
        a->set.classic = !a->set.classic;
        emu_classic_loading(a->set.classic);
        break;
    case MI_JOYSTICK: /* this game's joystick, and the one new games start with */
        a->set.joystick = a->map.joystick = (uint8_t)((a->map.joystick + dir + CJ_COUNT) % CJ_COUNT);
        play_buttons_save(a);
        break;
    case MI_ARROWS: a->set.arrows = (a->set.arrows + dir + ARROWS_COUNT) % ARROWS_COUNT; break;
    case MI_PICTURE: a->set.picture = (a->set.picture + dir + PICTURES) % PICTURES; break;
    case MI_SIZE: a->set.size = !a->set.size; break;
    case MI_WELCOME: a->set.welcome = !a->set.welcome; break;
    default: return;
    }
    app_settings_save(a);
}

static void
menu_input(struct app *a, struct nav const *n)
{
    int count = pages[a->menu_page].count;
    if (n->up) a->menu_row = (a->menu_row + count - 1) % count;
    if (n->down) a->menu_row = (a->menu_row + 1) % count;
    int item = app_menu_item(a);
    if (n->left) change(a, item, -1);
    if (n->right) change(a, item, 1);
    if (n->menu) {
        app_go(a, a->menu_from);
        return;
    }
    if (n->back) { /* from a page to the menu, with its category chosen; from the menu, away */
        if (a->menu_page == MP_MAIN) {
            app_go(a, a->menu_from);
            return;
        }
        int category = pages[a->menu_page].opened_by;
        a->menu_page = MP_MAIN;
        a->menu_row = 0;
        while (a->menu_row < pages[MP_MAIN].count - 1 && app_menu_item(a) != category)
            a->menu_row++;
        return;
    }
    if (!n->ok)
        return;
    for (int p = MP_MAIN + 1; p < MP_COUNT; p++)
        if (pages[p].opened_by == item) {
            a->menu_page = (enum menu_page)p;
            a->menu_row = 0;
            return;
        }
    switch (item) {
    case MI_RESUME: app_go(a, SC_PLAY); break;
    case MI_GAMES: home_open(a); break;
    case MI_IMPORT: home_import(a); break;
    case MI_SAVE: play_states_open(a, false); break;
    case MI_LOADSTATE: play_states_open(a, true); break;
    case MI_OSK:
        if (!a->osk)
            play_osk_toggle(a);
        app_go(a, SC_PLAY);
        break;
    case MI_BUTTONS:
        a->sub_row = 0;
        app_go(a, SC_BUTTONS);
        break;
    case MI_EXTRAS: extras_open(a, a->game_id); break;
    case MI_SHOT:
        play_screenshot(a);
        app_go(a, SC_PLAY);
        break;
    case MI_RESET:
        emu_reset(app_machine(a));
        a->loaded[0] = 0;
        app_go(a, SC_PLAY);
        break;
    case MI_TAPE:
        emu_tape_toggle();
        app_go(a, SC_PLAY);
        break;
    case MI_KEYS: app_go(a, SC_KEYS); break;
    case MI_EXIT: a->exit = true; break;
    default: change(a, item, 1); break;
    }
}

/* ---------------------------------------------------------------- input */

static void
input(struct app *a, struct app_input const *in, double now, struct emu_status const *st)
{
    struct kbd_snapshot const *k = &in->kbd;
    struct nav n = {0};
    uint16_t usages[KBD_PRESSES + KBD_MAX_KEYS];
    uint8_t tap_mods = 0;
    int taps = 0;
    bool menu_key = false, esc_key = false, fast_key = false, back_key = false;
    enum screen const was = a->screen;

    /* keys that went down since the last frame, however briefly */
    if (k->press_serial - a->serial > KBD_PRESSES)
        a->serial = k->press_serial - KBD_PRESSES;
    for (; a->serial != k->press_serial; a->serial++) {
        uint16_t u = k->press_usage[a->serial % KBD_PRESSES];
        if (u < 0xe0) {
            usages[taps++] = u;
            if (u < 256)
                a->pressed_with[u] = k->press_mods[a->serial % KBD_PRESSES];
        }
        tap_mods |= k->press_mods[a->serial % KBD_PRESSES];
        switch (u) {
        case 0x29: esc_key = true; break;
        case 0x3a: menu_key = true; break; /* F1 */
        case 0x2b: if (was == SC_HOME) n.tab = true; break;
        case 0x3b: /* F2 */
            if (was == SC_PLAY)
                play_state(a, false);
            n.genre = true;
            break;
        case 0x3c: /* F3 */
            if (was == SC_PLAY)
                play_state(a, true);
            n.sort = true;
            break;
        case 0x3d: /* F4 */
            if (was == SC_PLAY)
                emu_tape_toggle();
            n.favourite = true;
            break;
        case 0x42: /* F9 */
            if (was == SC_PLAY)
                play_screenshot(a);
            break;
        case 0x44: /* F11 */
            if (was == SC_PLAY)
                play_osk_toggle(a);
            break;
        case 0x3e: /* F5 */
            n.extras = true;
            if (was == SC_PLAY) {
                emu_reset(app_machine(a));
                a->loaded[0] = 0;
                app_toast(a, "Reset");
            }
            break;
        case 0x3f: /* F6 */
            change(a, MI_ARROWS, 1);
            snprintf(a->toast, sizeof(a->toast), "Arrow keys: %s", arrow_names[a->set.arrows]);
            a->toast_until = now + 3.0;
            break;
        case 0x43: /* F10: on the shelf, import from USB (while playing it is held to hurry) */
            if (was == SC_HOME)
                n.import = true;
            break;
        case 0x41: /* F8: to the games */
            if (was == SC_PLAY || was == SC_MENU) {
                home_open(a);
                return;
            }
            break;
        }
    }
    for (int i = 0; i < k->key_count; i++)
        fast_key |= k->keys[i] == 0x43; /* F10 */
    for (int i = 0; i < k->key_count; i++)
        back_key |= k->keys[i] == 0x40; /* F7 */

    if (was == SC_PLAY) {
        struct core_input ci, tapped;
        bool arrows_joy = a->set.arrows == ARROWS_JOYSTICK || (a->set.arrows == ARROWS_AUTO && !st->basic);
        keymap_spectrum(k->keys, k->key_count, k->modifiers, a->pressed_with, arrows_joy, &ci);
        keymap_spectrum(usages, taps, (uint8_t)(k->modifiers | tap_mods), a->pressed_with, arrows_joy, &tapped);
        if (taps) {
            ci.keys |= tapped.keys;
            ci.joy |= tapped.joy;
            if (ci.extended_key < 0)
                ci.extended_key = tapped.extended_key;
        }
        a->swallow_keys &= ci.keys;
        ci.keys &= ~a->swallow_keys;
        a->swallow_pad &= in->held;
        uint32_t pad = in->held & ~a->swallow_pad;
        if (a->osk) /* the pad types on the on-screen keyboard */
            play_osk_input(a, in->pressed & ~a->swallow_pad, pad, &ci);
        else
            play_pad(a, pad, &ci);
        if (ci.joy && !a->osk)
            ci.joy_type = (enum core_joystick)a->map.joystick;
        ci.joy_type = (enum core_joystick)a->map.joystick;
        if (in->pressed & PAD_TOUCHPAD)
            play_osk_toggle(a);
        bool fast = fast_key || (pad & PAD_R2);
        bool rewind = back_key || (pad & PAD_L2);
        if (menu_key || esc_key || (in->pressed & PAD_OPTIONS)) {
            app_open_menu(a);
            ci = (struct core_input){.extended_key = -1};
            fast = false;
            rewind = false;
        }
        emu_set_input(&ci);
        if (rewind != a->rewind)
            emu_rewind(a->rewind = rewind);
        if (fast != a->fast)
            emu_fast_forward(a->fast = fast);
        return;
    }

    /* lists and menus: the pad, and the keyboard with its own repeat */
    if (was == SC_BOOT)
        return;
    n.up = in->pressed & PAD_UP;
    n.down = in->pressed & PAD_DOWN;
    n.left = in->pressed & PAD_LEFT;
    n.right = in->pressed & PAD_RIGHT;
    n.ok = in->pressed & PAD_CROSS;
    n.back = (in->pressed & PAD_CIRCLE) || esc_key;
    n.menu = (in->pressed & PAD_OPTIONS) || menu_key;
    n.page_up = in->pressed & PAD_L2;
    n.page_down = in->pressed & PAD_R2;
    n.tab_prev = in->pressed & PAD_L1;
    n.tab_next = in->pressed & PAD_R1;
    n.favourite |= (in->pressed & PAD_SQUARE) != 0;
    n.search = in->pressed & PAD_TRIANGLE;
    n.genre |= (in->pressed & PAD_L3) != 0;
    n.sort |= (in->pressed & PAD_R3) != 0;
    n.extras |= (in->pressed & PAD_TOUCHPAD) != 0;
    uint16_t repeat = 0;
    for (int i = 0; i < k->key_count; i++)
        if ((k->keys[i] >= 0x4f && k->keys[i] <= 0x52) || k->keys[i] == 0x2a)
            repeat = k->keys[i];
    if (repeat != a->repeat_usage) {
        a->repeat_usage = repeat;
        a->repeat_at = now + 0.38;
    } else if (repeat && now >= a->repeat_at) {
        usages[taps++] = repeat;
        a->repeat_at = now + 0.06;
    }
    for (int i = 0; i < taps; i++) {
        uint16_t u = usages[i];
        n.up |= u == 0x52;
        n.down |= u == 0x51;
        n.left |= u == 0x50;
        n.right |= u == 0x4f;
        n.ok |= u == 0x28 || u == 0x58;
        n.erase |= u == 0x2a;
        n.remove |= u == 0x4c; /* Delete */
        n.page_up |= u == 0x4b;
        n.page_down |= u == 0x4e;
        /* letters, digits and punctuation, for the search */
        unsigned c = u < 256 ? keymap_uk_char(u, a->pressed_with[u]) : 0;
        if (c >= ' ' && c < 127 && n.typed_count < (int)sizeof(n.typed))
            n.typed[n.typed_count++] = (char)c;
    }
    if (was == SC_HOME) {
        home_input(a, &n);
    } else if (was == SC_MENU) {
        n.back |= n.erase;
        menu_input(a, &n);
    } else if (was == SC_STATES) {
        n.back |= n.erase;
        play_states_input(a, &n);
    } else if (was == SC_BUTTONS) {
        n.back |= n.erase;
        play_buttons_input(a, &n);
    } else if (was == SC_EXTRAS) {
        n.back |= n.erase;
        extras_input(a, &n, in->held);
    } else if (n.back || n.ok || n.menu || n.erase) {
        app_go(a, SC_MENU);
    }

    if (a->screen == SC_PLAY) {
        /* whatever chose this is still held: keep it from the Spectrum */
        struct core_input ci;
        keymap_spectrum(k->keys, k->key_count, k->modifiers, a->pressed_with, false, &ci);
        a->swallow_keys = ci.keys | CK_BIT(CK_ENTER);
        a->swallow_pad = in->held;
    }
}

/* ---------------------------------------------------------------- drawing */

static void
draw_spectrum(struct app *a, struct vkr *r, struct emu_status const *st)
{
    if (a->picture_id < 0 || st->picture != a->picture_seen) {
        emu_picture(a->pixels);
        a->picture_seen = st->picture;
        if (a->picture_id < 0)
            a->picture_id = vkr_image_create(r, CORE_W, CORE_H, a->pixels);
        else
            vkr_image_update(r, a->picture_id, a->pixels);
    }
    /* exact pixels: a whole number of 4K screen pixels for each Spectrum pixel */
    float zoom = VKR_H / (float)CORE_H;
    if (a->set.size)
        zoom = (float)(int)(VKR_H * vkr_scale(r) / CORE_H) / vkr_scale(r);
    float w = CORE_W * zoom, h = CORE_H * zoom;
    float x = (VKR_W - w) * 0.5f, y = (VKR_H - h) * 0.5f;
    if (a->picture_id < 0)
        return;
    if (a->set.picture == 3)
        vkr_image_crt(r, a->picture_id, x, y, w, h);
    else if (a->set.picture == 2)
        vkr_image(r, a->picture_id, x, y, w, h, 0.0f, VKR_RGB(255, 255, 255));
    else
        vkr_image_pixels(r, a->picture_id, x, y, w, h, a->set.picture == 1 ? 1.0f : 0.0f);
}

static void
draw_menu(struct app *a, struct vkr *r, struct emu_status const *st, struct app_input const *in)
{
    char value[64], line[320], name[260];
    vkr_rect(r, 0, 0, VKR_W, VKR_H, VKR_RGBA(4, 4, 10, 150));
    vkr_rrect(r, 90, 30, 860, 1020, 22, VKR_RGB(19, 20, 29)); /* solid: the picture behind never shows through */
    ui_stripes(r, 760, 30, 30, 80);
    vkr_text(r, VKR_SANS_BOLD, 40, 130, 46, WHITE, "Furry5ZX");
    snprintf(line, sizeof(line), "v%s beta, build %02d", F5_VERSION, F5_BUILD);
    vkr_text(r, VKR_MONO, 19, 134, 96, DIM, line);
    vkr_text(r, VKR_SANS_BOLD, 32, 140, 140, ACCENT, pages[a->menu_page].title);
    for (int row = 0; row < pages[a->menu_page].count; row++) {
        int i = pages[a->menu_page].item[row];
        bool category = menu_notes[i] != NULL, on = row == a->menu_row;
        /* the main menu's rows are taller: a category says what is in it */
        float step = a->menu_page == MP_MAIN ? 100.0f : 78.0f, tall = step - 12.0f;
        float y = 192.0f + (float)row * step;
        vkr_rrect(r, 118, y, 804, tall, 14, on ? ACCENT : VKR_RGBA(255, 255, 255, 10));
        uint32_t c = on ? VKR_RGB(20, 20, 26) : WHITE;
        float text_y = category ? y + 14.0f : y + (tall - 38.0f) * 0.5f;
        vkr_text(r, VKR_SANS_BOLD, 30, 146, text_y, c, menu_labels[i]);
        if (category) {
            vkr_text(r, VKR_SANS, 21, 146, y + 54, on ? c : DIM, menu_notes[i]);
            ui_text_right(r, VKR_SANS_BOLD, 38, 892, y + 22, on ? c : DIM, ">");
        }
        value[0] = 0;
        switch (i) {
        case MI_MACHINE:
            if (a->set.model)
                snprintf(value, sizeof(value), "Always %s", model_name(a->set.model));
            else
                snprintf(value, sizeof(value), "Automatic (now %s)", model_name(st->model));
            break;
        case MI_TAPE: snprintf(value, sizeof(value), "%s", !st->tape_inserted ? "no tape" : st->tape_playing ? "playing" : "stopped"); break;
        case MI_LOADING: snprintf(value, sizeof(value), "%s", a->set.classic ? "Real speed" : "Instant"); break;
        case MI_JOYSTICK: snprintf(value, sizeof(value), "%s", joy_names[a->map.joystick]); break;
        case MI_SAVE:
        case MI_LOADSTATE: snprintf(value, sizeof(value), "slot %d", a->slot + 1); break;
        case MI_ARROWS: snprintf(value, sizeof(value), "%s", arrow_names[a->set.arrows]); break;
        case MI_PICTURE: snprintf(value, sizeof(value), "%s", picture_names[a->set.picture]); break;
        case MI_SIZE: snprintf(value, sizeof(value), "%s", size_names[a->set.size]); break;
        case MI_WELCOME: snprintf(value, sizeof(value), "%s", a->set.welcome ? "On" : "Off"); break;
        }
        if (value[0])
            ui_text_right(r, VKR_SANS, 26, 896, text_y + 3, on ? c : DIM, value);
    }
    vkr_text(r, VKR_SANS, 20, 134, 1010, DIM,
             a->menu_page == MP_MAIN ? "Enter or Cross: choose     Circle or Esc: close"
                                     : "Left and Right change     Enter or Cross choose     Circle or Esc: back");

    vkr_rrect(r, 1010, 860, 820, 150, 18, PANEL);
    vkr_text(r, VKR_SANS_BOLD, 28, 1045, 880, in->kbd.connected ? VKR_RGB(90, 220, 130) : ACCENT,
             in->kbd.connected ? "USB keyboard connected" : "No USB keyboard: plug one in to type");
    ui_fit(r, VKR_SANS, 25, 750, a->loaded[0] ? a->loaded : "Nothing loaded", name, sizeof(name));
    vkr_text(r, VKR_SANS, 25, 1045, 926, DIM, name);
    vkr_text(r, VKR_SANS, 25, 1045, 964, DIM, in->connected ? "Controller connected" : "No controller");
}

static void
draw_keys(struct vkr *r)
{
    static char const *const keyboard[][2] = {
        {"Letters, numbers", "as printed"},
        {"Shift", "CAPS SHIFT"},
        {"Ctrl", "SYMBOL SHIFT"},
        {"Punctuation", "typed as on your UK keyboard"},
        {"Backspace", "delete"},
        {"Shift + Space", "BREAK"},
        {"Arrows", "cursor keys in BASIC, joystick in games"},
        {"Tab or Alt", "joystick fire"},
        {"Esc or F1", "menu"},
        {"F2 / F3", "save and load the state"},
        {"F4", "tape play or stop"},
        {"F5", "reset"},
        {"F6", "change what the arrows do"},
        {"F7 (hold)", "rewind"},
        {"F8", "back to the games"},
        {"F9 / F11", "screenshot, on-screen keyboard"},
        {"F10", "fast forward (hold), on the shelf: import from USB"},
    };
    static char const *const pad[][2] = {
        {"D-pad, left stick", "joystick"}, {"Cross", "fire"},   {"Square", "SPACE"},  {"Triangle", "ENTER"},
        {"Circle", "0"},                   {"L1", "1"},         {"R1", "2"},          {"R2 (hold)", "fast forward"},
        {"Touchpad", "on-screen keyboard"}, {"Options", "menu"},  {"L2 (hold)", "rewind"}, {"", "Change them per game in"},
        {"", "the menu: Controller buttons"},
    };
    vkr_rect(r, 0, 0, VKR_W, VKR_H, VKR_RGBA(4, 4, 10, 190));
    vkr_rrect(r, 90, 60, 1740, 960, 22, PANEL);
    ui_stripes(r, 1640, 60, 30, 80);
    vkr_text(r, VKR_SANS_BOLD, 44, 135, 88, WHITE, "Keyboard and pad guide");
    vkr_text(r, VKR_SANS_BOLD, 30, 135, 180, ACCENT, "Keyboard");
    for (size_t i = 0; i < sizeof(keyboard) / sizeof(keyboard[0]); i++) {
        float y = 224.0f + (float)i * 43.0f;
        vkr_text(r, VKR_SANS_BOLD, 26, 135, y, WHITE, keyboard[i][0]);
        vkr_text(r, VKR_SANS, 26, 400, y, DIM, keyboard[i][1]);
    }
    vkr_text(r, VKR_SANS_BOLD, 30, 1090, 180, ACCENT, "Controller");
    for (size_t i = 0; i < sizeof(pad) / sizeof(pad[0]); i++) {
        float y = 232.0f + (float)i * 49.0f;
        vkr_text(r, VKR_SANS_BOLD, 26, 1090, y, WHITE, pad[i][0]);
        vkr_text(r, VKR_SANS, 26, 1390, y, DIM, pad[i][1]);
    }
    vkr_text(r, VKR_SANS, 22, 135, 972, DIM, "Enter, Esc, Cross or Circle: back");
}

void
app_frame(struct app *a, struct app_input const *in, double now, struct vkr *r)
{
    struct emu_status st;
    a->now = now;
    if (!a->env.threaded) {
        fetch_tick();
        covers_tick();
    }
    if (a->screen == SC_BOOT) {
        if (a->boot_started < 0)
            a->boot_started = now;
        if (__atomic_load_n(&a->db_done, __ATOMIC_ACQUIRE) && now - a->boot_started > 1.4) {
            home_ready(a);
            home_open(a);
            if (a->set.welcome) {
                home_welcome(a, true);
                a->at_welcome = true; /* the menu then offers the games first */
            }
        }
    }
    emu_status(&st);
    if (!a->running_model || st.loads != a->loads_seen)
        a->running_model = st.model;
    input(a, in, now, &st);
    if (a->screen == SC_HOME)
        home_update(a);
    bool paused = a->screen != SC_PLAY;
    if (paused != a->paused) {
        emu_pause(a->paused = paused);
        if (paused && a->fast)
            emu_fast_forward(a->fast = false);
        if (paused && a->rewind)
            emu_rewind(a->rewind = false);
    }
    emu_status(&st);
    if (st.loads != a->loads_seen) {
        a->loads_seen = st.loads;
        a->running_model = st.model;
        if (!st.load_result) {
            app_toast(a, "That file could not be loaded");
            a->loaded[0] = 0;
        } else {
            char text[80];
            snprintf(text, sizeof(text), "Loading on the Spectrum %s", model_name(st.model));
            app_toast(a, text);
        }
    }

    vkr_begin_frame(r);
    if (a->screen == SC_BOOT) {
        boot_draw(a, r);
        return;
    }
    if (st.states != a->states_seen) {
        a->states_seen = st.states;
        char text[60];
        if (st.state_ok)
            snprintf(text, sizeof(text), "State %s, slot %d", st.state_was_load ? "loaded" : "saved", a->slot + 1);
        else
            snprintf(text, sizeof(text), "The state could not be %s", st.state_was_load ? "loaded" : "saved");
        app_toast(a, text);
        if (st.state_ok && st.state_was_load)
            memset(a->cheat_on, 0, sizeof(a->cheat_on));
    }
    if (a->screen == SC_EXTRAS) {
        extras_draw(a, r);
    } else if (a->screen == SC_HOME || (a->screen != SC_PLAY && a->menu_from == SC_HOME)) {
        home_draw(a, r, in);
    } else {
        vkr_rect(r, 0, 0, VKR_W, VKR_H, VKR_RGB(6, 6, 10));
        draw_spectrum(a, r, &st);
    }
    if (a->screen == SC_MENU)
        draw_menu(a, r, &st, in);
    else if (a->screen == SC_KEYS)
        draw_keys(r);
    else if (a->screen == SC_STATES)
        play_states_draw(a, r);
    else if (a->screen == SC_BUTTONS)
        play_buttons_draw(a, r);
    else if (a->screen == SC_PLAY) {
        if (a->fast)
            vkr_text(r, VKR_SANS_BOLD, 30, 40, 40, ACCENT, "FAST");
        if (st.rewinding) {
            char back[60];
            snprintf(back, sizeof(back), "REWIND  %u s left", (st.rewind_ms + 999) / 1000);
            vkr_text(r, VKR_SANS_BOLD, 30, 40, 120, ACCENT, back);
        }
        if (st.tape_loading)
            vkr_text(r, VKR_SANS_BOLD, 30, 40, 80, ACCENT, "TAPE");
        if (a->osk)
            play_osk_draw(a, r);
        if (a->at_welcome) {
            vkr_text(r, VKR_SANS_BOLD, 24, 40, 940, ACCENT, "Options or Esc");
            vkr_text(r, VKR_SANS, 23, 40, 976, WHITE, "for your games");
            vkr_text(r, VKR_SANS, 19, 40, 1024, DIM, "This can be turned");
            vkr_text(r, VKR_SANS, 19, 40, 1048, DIM, "off in the menu");
        } else if (now < a->hint_until) {
            vkr_text(r, VKR_SANS, 23, 40, 1000, DIM, "Esc or Options");
            vkr_text(r, VKR_SANS, 23, 40, 1030, DIM, "for the menu");
        }
    }
    if (now < a->toast_until) {
        float w = vkr_text_width(r, VKR_SANS_BOLD, 28, a->toast) + 60.0f;
        float y = a->screen == SC_PLAY ? 30.0f : 936.0f;
        float x = a->screen == SC_PLAY ? VKR_W - w - 40.0f : (VKR_W - w) * 0.5f;
        vkr_rrect(r, x, y, w, 62, 14, VKR_RGB(40, 42, 60));
        vkr_text(r, VKR_SANS_BOLD, 28, x + 30, y + 14, WHITE, a->toast);
    }
}
