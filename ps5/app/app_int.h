/*
 * Shared inside the app: its state, and the pieces app.c (machine and menu) and home.c (the game
 * lists) give each other.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdio.h>
#include "app.h"
#include "keymap.h"
#include "covers.h"
#include "import.h"
#include "ui.h"
#include "../db/db.h"
#include "../net/fetch.h"
#include "../net/net.h"
#include "../../core/emu.h"

#define MAX_MINE 1200
#define MAX_FAVOURITES 600

enum screen { SC_BOOT, SC_HOME, SC_PLAY, SC_MENU, SC_KEYS, SC_STATES, SC_BUTTONS, SC_EXTRAS };
enum tab { TAB_MINE, TAB_LIBRARY };

/* what the menu can hold; the MI_CAT_ rows open a page of their own */
enum menu_item {
    MI_RESUME, MI_GAMES, MI_CAT_GAME, MI_CAT_TAPE, MI_CAT_CONTROLS, MI_CAT_DISPLAY, MI_IMPORT, MI_EXIT,
    MI_SAVE, MI_LOADSTATE, MI_SHOT, MI_EXTRAS, MI_RESET,
    MI_MACHINE, MI_TAPE, MI_LOADING,
    MI_JOYSTICK, MI_ARROWS, MI_BUTTONS, MI_OSK, MI_KEYS,
    MI_PICTURE, MI_SIZE, MI_WELCOME,
    MI_COUNT
};
enum menu_page { MP_MAIN, MP_GAME, MP_TAPE, MP_CONTROLS, MP_DISPLAY, MP_COUNT };
enum popup { POP_NONE, POP_GENRE, POP_TYPE, POP_DOWNLOAD, POP_DELETE, POP_IMPORT };

struct settings {
    int model, joystick, arrows, picture, size, classic, tab, sort, view, welcome, filter;
};

enum mine_kind { MINE_BASIC, MINE_WELCOME, MINE_FILE, MINE_DOWNLOAD, MINE_USB };
enum filter { FILTER_ALL, FILTER_FAVOURITES, FILTER_RECENT, FILTER_COUNT };
#define MAX_RECENT 30

struct mine {
    char name[256];  /* the file's name */
    char title[200]; /* what the list shows */
    uint32_t id;     /* in the database, or 0 */
    uint32_t match;  /* your own file: the title it seems to be */
    uint16_t model;  /* machine it wants, or 0 */
    uint8_t kind;
    uint8_t usb;     /* which stick, for MINE_USB */
    bool favourite;
};

#define COVER_TEXTURES 28
#define DUMMY_COVERS 4

/* What a frame's keyboard and pad mean to a list or menu. */
struct nav {
    bool up, down, left, right, ok, back, page_up, page_down;
    bool tab_prev, tab_next, tab, favourite, search, genre, sort, menu, erase, extras, remove, import;
    char typed[8];
    int typed_count;
};

#define SLOTS 5
#define MAX_EXTRAS 24

/* the pad buttons that can be given a job, and the jobs: a joystick direction or any Spectrum key */
enum { PB_UP, PB_DOWN, PB_LEFT, PB_RIGHT, PB_CROSS, PB_SQUARE, PB_TRIANGLE, PB_CIRCLE, PB_L1, PB_R1, PB_COUNT };
enum { PT_NONE, PT_UP, PT_DOWN, PT_LEFT, PT_RIGHT, PT_FIRE, PT_KEYS };
#define PT_COUNT (PT_KEYS + CK_COUNT)
struct padmap {
    uint8_t target[PB_COUNT];
    uint8_t joystick;
};

struct trainer {
    char name[100];
    struct emu_poke poke[EMU_TRAINER_POKES];
    int count;
    bool unusable;
};

struct extras {
    uint32_t id;
    struct db_extra file[MAX_EXTRAS];
    int count, row, top;
    enum screen from;
    bool focus, ready, failed, view_stale;
    char local[700];
    char *text, **lines;
    int line_count, scroll;
    uint32_t *picture;
    int pic_w, pic_h, view_image;
    float zoom, fit, cx, cy;
    struct trainer trainer[EMU_TRAINERS];
    int trainer_count, cheat_row;
};

struct app {
    struct app_env env;
    struct settings set;
    enum screen screen, menu_from;
    int menu_row;           /* on the page shown */
    enum menu_page menu_page;
    bool exit, paused, fast, rewind;
    double now, toast_until, hint_until, boot_started;
    char toast[200];

    /* the machine */
    char loaded[256]; /* what was last loaded */
    unsigned loads_seen;
    int running_model;
    int picture_id;
    unsigned picture_seen;
    uint32_t pixels[CORE_W * CORE_H];

    /* keyboard */
    uint32_t serial; /* presses already handled */
    uint8_t pressed_with[256];
    uint64_t swallow_keys; /* Spectrum keys still down from a menu: ignored until let go */
    uint32_t swallow_pad;
    uint16_t repeat_usage;
    double repeat_at;

    /* the games database, loaded in the background */
    struct db *db;
    volatile int db_progress;
    volatile bool db_done;

    /* home */
    enum tab tab;
    enum popup popup;
    struct mine mine[MAX_MINE];
    int mine_count, mine_row, mine_top;
    struct db_query query;
    int *results;
    int result_count, lib_row, lib_top;
    int pop_row;
    char doomed[256];            /* the download POP_DELETE asks about */
    bool imported;               /* the shelf has caught up with a finished import */
    char favourites[MAX_FAVOURITES][270];
    int favourite_count;
    char recent[MAX_RECENT][270]; /* newest first */
    int recent_count;
    unsigned usb_seen;            /* the sticks with a games folder at the last look */
    double usb_look;

    /* the cover flow */
    float flow_at;          /* the position shown, gliding towards mine_row */
    double flow_time;
    struct {
        uint32_t id;
        int image;
        double used;
    } cover[COVER_TEXTURES];
    int dummy_image[DUMMY_COVERS], welcome_image, basic_image;
    bool art_loaded;
    bool at_welcome;        /* the start-up welcome program is what is running */

    /* the picture of the title in view */
    uint32_t view_id;
    double view_since;
    bool view_asked;
    int screen_image;
    uint32_t screen_image_id; /* whose picture the image holds */

    /* the game that is running */
    char game_key[260];
    uint32_t game_id;
    struct padmap map;
    int preset, sub_row;
    bool osk, osk_down;
    int osk_row, osk_col, osk_key;
    uint64_t osk_latched;
    int slot;
    bool states_load, thumbs_stale, slot_used[SLOTS];
    int thumb[SLOTS];
    unsigned states_seen;
    bool cheat_on[EMU_TRAINERS];
    struct extras extras;

    /* a download being waited for */
    uint32_t want_id;
    uint16_t want_model;
    char want_title[200];
    char want_file[700];
};

void app_toast(struct app *a, char const *text);
void app_go(struct app *a, enum screen s);
/* Starts the machine on a file (model 0: the chosen machine, or what the file asks for). */
void app_play(struct app *a, char const *path, char const *title, int model, uint32_t id);
void app_open_menu(struct app *a);
/* The menu_item under the cursor (tests). */
int app_menu_item(struct app const *a);
/* The machine for BASIC and Reset: the chosen one, or the one running. */
int app_machine(struct app const *a);
void app_settings_save(struct app *a);

char const *app_joystick_name(int joystick);

void play_set_game(struct app *a, char const *path, uint32_t id);
char const *play_key_name(int key);
void play_buttons_load(struct app *a);
void play_buttons_save(struct app *a);
void play_pad(struct app *a, uint32_t held, struct core_input *ci);
void play_buttons_input(struct app *a, struct nav const *n);
void play_buttons_draw(struct app *a, struct vkr *r);
void play_osk_toggle(struct app *a);
void play_osk_input(struct app *a, uint32_t pressed, uint32_t held, struct core_input *ci);
void play_osk_draw(struct app *a, struct vkr *r);
void play_state(struct app *a, bool load);
void play_screenshot(struct app *a);
void play_states_open(struct app *a, bool load);
void play_states_input(struct app *a, struct nav const *n);
void play_states_draw(struct app *a, struct vkr *r);

void extras_open(struct app *a, uint32_t id);
void extras_input(struct app *a, struct nav const *n, uint32_t held);
void extras_draw(struct app *a, struct vkr *r);

void home_screen_pixels(uint8_t const *scr, uint32_t *out);
/* Runs the built-in welcome program. */
void home_welcome(struct app *a, bool startup);
void flow_input(struct app *a, struct nav const *n);
void flow_draw(struct app *a, struct vkr *r);
void home_init(struct app *a);
void home_ready(struct app *a); /* the database has arrived */
void home_open(struct app *a);
void home_import(struct app *a); /* from the menu or the shelf: copies the games off a stick */
void home_input(struct app *a, struct nav const *n);
void home_update(struct app *a);
void home_draw(struct app *a, struct vkr *r, struct app_input const *in);
void boot_draw(struct app *a, struct vkr *r);
