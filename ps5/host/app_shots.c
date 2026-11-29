/*
 * Desktop test run: drives the whole app with a scripted keyboard and pad against a pretend
 * network, checks what happens, and saves screenshots.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <dirent.h>
#include <stdarg.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../../core/core.h"
#include <sys/stat.h>
#include "../app/app_int.h"
#include "vk_host.h"

extern int fake_net_requests, fake_net_fail;
extern char fake_net_last[];
extern char const *fake_net_game_file;

static struct app *app;
static struct vk_host *host;
static struct app_input in;
static double now = 1.0;
static char const *outdir;

static void
draw(struct vkr *r, void *user)
{
    (void)user;
    app_frame(app, &in, now, r);
}

static void
hlog(char const *fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    fprintf(stderr, "[app] ");
    vfprintf(stderr, fmt, a);
    fputc('\n', stderr);
    va_end(a);
}

/* n display frames; the emulator gets one frame for each, and its sound is drained */
static int step_line; /* the last waiting loop begun, for the report */

static void
frames(int n, uint32_t pressed, uint32_t held, char const *png)
{
    static long total;
    if ((total += n) > 40000) {
        fprintf(stderr, "[test] FAIL: stuck in the loop at line %d (screen %d, menu row %d)\n", step_line,
                app ? (int)app->screen : -1, app ? app->menu_row : -1);
        exit(4);
    }
    for (int i = 0; i < n; i++) {
        char path[512];
        int16_t pcm[960 * 2];
        in.pressed = i == 0 ? pressed : 0;
        in.held = held | in.pressed;
        in.connected = true;
        now += 1.0 / 50.0;
        snprintf(path, sizeof(path), "%s/%s", outdir, png ? png : "");
        if (!vk_host_render(host, draw, NULL, i == n - 1 && png ? path : NULL)) {
            fprintf(stderr, "render failed\n");
            exit(3);
        }
        emu_tick();
        app_audio_pull(app, pcm, 960);
    }
}

static void
pad(uint32_t button)
{
    frames(2, button, 0, NULL);
    frames(1, 0, 0, NULL);
}

static void
key(uint16_t usage, uint8_t mods)
{
    if (mods) { /* the modifier goes down first, as on a real keyboard */
        in.kbd.modifiers = mods;
        frames(3, 0, 0, NULL);
    }
    in.kbd.press_usage[in.kbd.press_serial % KBD_PRESSES] = usage;
    in.kbd.press_mods[in.kbd.press_serial % KBD_PRESSES] = mods;
    in.kbd.press_serial++;
    in.kbd.modifiers = mods;
    in.kbd.keys[0] = usage;
    in.kbd.key_count = 1;
    frames(4, 0, 0, NULL);
    in.kbd.key_count = 0;
    in.kbd.modifiers = 0;
    frames(6, 0, 0, NULL);
}

static void
type(char const *text)
{
    for (; *text; text++)
        key(*text == ' ' ? 0x2c : (uint16_t)(0x04 + *text - 'a'), 0);
}

enum { K_ENTER = 0x28, K_ESC = 0x29, K_BACKSPACE = 0x2a, K_TAB = 0x2b, K_F1 = 0x3a, K_F2 = 0x3b, K_F3 = 0x3c,
       K_F4 = 0x3d, K_F8 = 0x41, K_F9 = 0x42, K_LEFT = 0x50, K_RIGHT = 0x4f, K_DOWN = 0x51, K_UP = 0x52 };

static uint32_t pixels[CORE_W * CORE_H];

/* In the open menu: puts the cursor on `item`, opening `category` first when they differ. */
static void
menu_to(int category, int item)
{
    for (int k = 0; k < 12 && app_menu_item(app) != category; k++)
        pad(PAD_DOWN);
    if (app_menu_item(app) != category) {
        fprintf(stderr, "menu: no category %d\n", category);
        exit(4);
    }
    if (category == item)
        return;
    pad(PAD_CROSS);
    for (int k = 0; k < 12 && app_menu_item(app) != item; k++)
        pad(PAD_DOWN);
    if (app_menu_item(app) != item) {
        fprintf(stderr, "menu: no item %d\n", item);
        exit(4);
    }
}

static uint32_t
border(void)
{
    emu_picture(pixels);
    return pixels[8 * CORE_W + 8];
}

static uint64_t
picture_hash(void)
{
    uint64_t h = 1469598103934665603ull;
    emu_picture(pixels);
    for (int i = 0; i < CORE_W * CORE_H; i++)
        h = (h ^ pixels[i]) * 1099511628211ull;
    return h;
}

static int
count_files(char const *dir, char *first, size_t cap)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    int n = 0;
    if (!d)
        return -1;
    while ((e = readdir(d)))
        if (e->d_name[0] != '.') {
            if (!n++ && first)
                snprintf(first, cap, "%s", e->d_name);
        }
    closedir(d);
    return n;
}

static void
write_file(char const *dir, char const *name, char const *text)
{
    char path[900];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    FILE *f = fopen(path, "wb");
    if (f) {
        fputs(text, f);
        fclose(f);
    }
}

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "[test] FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)

static int
check_keys(void)
{
    struct core_input ci;
    uint16_t two = 0x1f, up = 0x52, y = 0x2f;
    keymap_spectrum(&two, 1, 0x02, NULL, false, &ci); /* Shift 2 is a double quote */
    CHECK(ci.keys == (CK_BIT(CK_SYMBOL) | CK_BIT(CK_P)));
    keymap_spectrum(&two, 1, 0, NULL, false, &ci);
    CHECK(ci.keys == CK_BIT(CK_2));
    keymap_spectrum(&up, 1, 0, NULL, false, &ci);
    CHECK(ci.keys == (CK_BIT(CK_CAPS) | CK_BIT(CK_7)) && !ci.joy);
    keymap_spectrum(&up, 1, 0, NULL, true, &ci);
    CHECK(ci.joy == CJ_UP && !ci.keys);
    keymap_spectrum(&y, 1, 0, NULL, false, &ci); /* [ needs extended mode */
    CHECK(ci.extended_key == CK_Y);
    CHECK(keymap_uk_char(0x20, 0x20) == 0xa3);
    uint8_t with[256] = {0};
    with[0x1f] = 0x02; /* Shift let go before the 2: still the quote, not a 2 */
    keymap_spectrum(&two, 1, 0, with, false, &ci);
    CHECK(ci.keys == (CK_BIT(CK_SYMBOL) | CK_BIT(CK_P)));
    printf("[test] keyboard to Spectrum keys: ok\n");
    return 0;
}

int
main(int argc, char **argv)
{
    if (argc < 5) {
        fprintf(stderr, "usage: app_shots <data-dir> <asset-dir> <shot-dir> <game-zip> [height]\n");
        return 2;
    }
    unsigned h = argc > 5 ? (unsigned)atoi(argv[5]) : 1080;
    char fonts[400], path[600], first[300];
    struct app_env env;
    struct emu_status st;
    outdir = argv[3];
    fake_net_game_file = argv[4];
    if (check_keys())
        return 1;
    snprintf(fonts, sizeof(fonts), "%s/fonts", argv[2]);
    host = vk_host_create(h * 16 / 9, h, fonts);
    if (!host)
        return 1;
    snprintf(path, sizeof(path), "%s/roms", argv[1]);
    mkdir(path, 0777);
    write_file(path, "Zebra Run.z80", "not a real file");
    write_file(path, "attic.tap", "not a real file");
    write_file(path, "notes.txt", "ignored");
    memset(&env, 0, sizeof(env));
    snprintf(env.data_dir, sizeof(env.data_dir), "%s", argv[1]);
    snprintf(env.asset_dir, sizeof(env.asset_dir), "%s", argv[2]);
    env.log = hlog;
    env.threaded = false;
    app = app_create(&env);
    if (!app)
        return 1;
    in.kbd.available = in.kbd.connected = true;

    /* boot screen, then the games */
    frames(30, 0, 0, "01_boot.png");
    CHECK(app->screen == SC_BOOT);
    frames(60, 0, 0, NULL);
    CHECK(app->screen == SC_PLAY && app->at_welcome && app->db);
    frames(250, 0, 0, "02_welcome_at_start.png");
    emu_status(&st);
    CHECK(st.load_result == 2 && st.model == 48);
    key(K_ESC, 0);
    CHECK(app->screen == SC_MENU && app->menu_row == 1); /* "Back to games" is ready */
    key(K_ENTER, 0);
    frames(60, 0, 0, "02_my_games.png");
    CHECK(app->screen == SC_HOME && app->tab == TAB_MINE && app->mine_count == 4 && !app->set.view);
    printf("[test] the welcome program runs at start-up, then your games: ok\n");
    key(K_RIGHT, 0);
    CHECK(app->mine_row == 1);
    frames(40, 0, 0, "02_flow_welcome.png");
    key(K_LEFT, 0);
    key(K_LEFT, 0);
    CHECK(app->mine_row == 3); /* it goes round */
    type("a");
    CHECK(!strcmp(app->mine[app->mine_row].name, "attic.tap") && !strcmp(app->mine[app->mine_row].title, "attic"));
    frames(40, 0, 0, "02_flow_file.png");
    key(K_F3, 0);
    frames(5, 0, 0, "02_list.png");
    CHECK(app->set.view == 1);
    key(K_F3, 0);
    CHECK(app->set.view == 0);
    while (app->mine[app->mine_row].kind != MINE_BASIC)
        key(K_LEFT, 0);
    printf("[test] the tapes turn, jump to a letter, and can be a list: ok\n");

    /* BASIC from the list, and typing */
    key(K_ENTER, 0);
    frames(150, 0, 0, NULL);
    emu_status(&st);
    CHECK(app->screen == SC_PLAY && st.basic);
    uint32_t grey = border();
    type("b");
    key(0x1f, 0);
    key(K_ENTER, 0);
    frames(20, 0, 0, "03_basic.png");
    CHECK(border() != grey && (border() & 0xff) > 0x80);
    printf("[test] BASIC from the list takes typing: ok\n");

    key(K_ESC, 0);
    frames(5, 0, 0, "04_menu.png");
    CHECK(app->screen == SC_MENU);
    emu_status(&st);
    unsigned before = st.frames;
    frames(10, 0, 0, NULL);
    emu_status(&st);
    CHECK(st.frames == before);
    key(K_DOWN, 0);
    key(K_ENTER, 0); /* back to games */
    CHECK(app->screen == SC_HOME);
    printf("[test] the menu pauses, and goes back to the games: ok\n");

    /* the library: tab, search by typing, picture, download */
    key(K_TAB, 0);
    frames(40, 0, 0, "05_library.png");
    CHECK(app->tab == TAB_LIBRARY && app->result_count > 15000);
    key(K_F3, 0);
    frames(40, 0, 0, "06_by_rating.png");
    CHECK(app->query.sort == DB_BY_SCORE);
    type("knight lore");
    frames(40, 0, 0, "07_search.png");
    CHECK(app->result_count > 0 && app->result_count < 40);
    /* find a title in the results that may be downloaded */
    CHECK(db_get(app->db, app->results[app->lib_row])->state == DB_PLAYABLE);
    CHECK(strstr(fake_net_last, ".scr") && strstr(fake_net_last, "https://spectrumcomputing.co.uk/"));
    printf("[test] search finds titles and shows a loading screen: ok\n");

    fake_net_fail = 1;
    key(K_ENTER, 0);
    frames(10, 0, 0, "08_offline.png");
    CHECK(app->screen == SC_HOME && app->popup == POP_NONE && strstr(app->toast, "Download failed"));
    fake_net_fail = 0;
    printf("[test] no network gives a message: ok\n");

    uint32_t wanted = db_get(app->db, app->results[app->lib_row])->number;
    in.kbd.press_usage[in.kbd.press_serial % KBD_PRESSES] = K_ENTER;
    in.kbd.press_mods[in.kbd.press_serial++ % KBD_PRESSES] = 0;
    frames(1, 0, 0, "09_downloading.png");
    CHECK(app->popup == POP_DOWNLOAD);
    frames(200, 0, 0, "10_downloaded_running.png");
    emu_status(&st);
    CHECK(app->screen == SC_PLAY && st.load_result == 2);
    snprintf(path, sizeof(path), "%s/downloads", argv[1]);
    CHECK(count_files(path, first, sizeof(first)) == 1 && strstr(first, " [") && strstr(first, ".zip") &&
          !strstr(first, ".part"));
    printf("[test] download, save and play: ok (%s)\n", first);

    /* it is now in My Games, plays without the network, and can be a favourite */
    key(K_F8, 0);
    key(K_TAB, 0);
    CHECK(app->tab == TAB_MINE && app->mine_count == 5);
    int row = 0;
    while ((step_line = __LINE__), row < app->mine_count && app->mine[row].kind != MINE_DOWNLOAD)
        row++;
    CHECK(row < app->mine_count && app->mine[row].id == wanted && !strchr(app->mine[row].title, '['));
    while ((step_line = __LINE__), app->mine_row != row)
        key(K_DOWN, 0);
    key(K_F4, 0);
    frames(60, 0, 0, "11_favourite.png");
    CHECK(app->mine[row].favourite);
    key(K_F8, 0);
    fake_net_fail = 1;
    key(K_ENTER, 0);
    frames(100, 0, 0, NULL);
    emu_status(&st);
    CHECK(app->screen == SC_PLAY && st.load_result == 2);
    fake_net_fail = 0;
    printf("[test] downloaded games play offline and keep as favourites: ok\n");

    /* the pad: back to the library, genre picker, on-screen keyboard, refused title */
    pad(PAD_OPTIONS);
    pad(PAD_DOWN);
    pad(PAD_CROSS);
    CHECK(app->screen == SC_HOME);
    pad(PAD_R1);
    key(K_ESC, 0); /* clears the search */
    CHECK(app->tab == TAB_LIBRARY && !app->query.text[0]);
    pad(PAD_L3);
    pad(PAD_DOWN);
    pad(PAD_DOWN);
    frames(3, 0, 0, "12_genre.png");
    pad(PAD_CROSS);
    CHECK(app->query.category == 2);
    pad(PAD_TRIANGLE);
    /* M, A, N, I, C with the on-screen keys (ten to a row) */
    static int const letters[] = {12, 0, 13, 8, 2};
    for (int i = 0; i < 5; i++) {
        while ((step_line = __LINE__), app->pop_row / 10 < letters[i] / 10) pad(PAD_DOWN);
        while ((step_line = __LINE__), app->pop_row / 10 > letters[i] / 10) pad(PAD_UP);
        while ((step_line = __LINE__), app->pop_row < letters[i]) pad(PAD_RIGHT);
        while ((step_line = __LINE__), app->pop_row > letters[i]) pad(PAD_LEFT);
        pad(PAD_CROSS);
    }
    frames(3, 0, 0, "13_screen_keyboard.png");
    CHECK(!strcmp(app->query.text, "MANIC"));
    pad(PAD_CIRCLE);
    CHECK(app->popup == POP_NONE);
    printf("[test] genre picker and on-screen keyboard: ok\n");
    type(" miner"); /* pictured before the loading screen arrives */
    frames(1, 0, 0, "13_library.png");
    for (int i = 0; i < 6; i++)
        key(K_BACKSPACE, 0);
    CHECK(!strcmp(app->query.text, "MANIC"));

    app->query.everything = true; /* show a title that may not be downloaded */
    key(K_BACKSPACE, 0);
    type("c miner");
    int i = 0;
    while ((step_line = __LINE__), i < app->result_count && db_get(app->db, app->results[i])->number != 3012)
        i++;
    CHECK(i < app->result_count);
    while ((step_line = __LINE__), app->lib_row < i)
        key(K_DOWN, 0);
    int asked = fake_net_requests;
    key(K_ENTER, 0);
    frames(40, 0, 0, "14_denied.png");
    CHECK(app->screen == SC_HOME && app->popup == POP_NONE && strstr(app->toast, "Not available"));
    CHECK(fake_net_requests <= asked + 1); /* at most its picture */
    printf("[test] a title still on sale is not downloaded: ok\n");
    app->query.everything = false;

    /* a broken file of your own */
    key(K_ESC, 0);
    key(K_ESC, 0);
    CHECK(app->tab == TAB_MINE);
    while ((step_line = __LINE__), strcmp(app->mine[app->mine_row].name, "attic.tap"))
        key(K_DOWN, 0);
    key(K_ENTER, 0);
    frames(200, 0, 0, "15_bad_file.png");
    emu_status(&st);
    CHECK(st.load_result == 0 && st.basic);
    printf("[test] a broken file is refused: ok\n");

    /* the welcome program: a state saved and brought back, and a screenshot */
    key(K_F8, 0);
    while ((step_line = __LINE__), app->mine[app->mine_row].kind != MINE_WELCOME)
        key(K_UP, 0);
    key(K_ENTER, 0);
    frames(250, 0, 0, "20_welcome.png");
    uint64_t clean = picture_hash();
    key(K_F2, 0);
    frames(10, 0, 0, NULL);
    CHECK(strstr(app->toast, "State saved"));
    key(0x1d, 0); /* z */
    frames(60, 0, 0, NULL);
    CHECK(picture_hash() != clean);
    key(K_F3, 0);
    frames(60, 0, 0, "21_state_loaded.png");
    CHECK(strstr(app->toast, "State loaded") && picture_hash() == clean);
    pad(PAD_OPTIONS);
    menu_to(MI_CAT_GAME, MI_SAVE);
    pad(PAD_CROSS); /* Save state: the slots */
    pad(PAD_RIGHT);
    pad(PAD_CROSS);
    frames(20, 0, 0, NULL);
    CHECK(app->screen == SC_PLAY && app->slot == 1);
    pad(PAD_OPTIONS);
    menu_to(MI_CAT_GAME, MI_LOADSTATE);
    pad(PAD_CROSS);
    frames(3, 0, 0, "22_slots.png");
    CHECK(app->screen == SC_STATES && app->slot_used[0] && app->slot_used[1] && !app->slot_used[2]);
    pad(PAD_CIRCLE); /* the slots, the page, the menu */
    pad(PAD_CIRCLE);
    pad(PAD_CIRCLE);
    CHECK(app->screen == SC_PLAY);
    key(K_F9, 0);
    snprintf(path, sizeof(path), "%s/screenshots", argv[1]);
    CHECK(count_files(path, first, sizeof(first)) == 1 && strstr(first, "welcome 001.png"));
    printf("[test] save states, slots and screenshots: ok\n");

    /* the on-screen keyboard types Q */
    frames(30, 0, 0, NULL);
    pad(PAD_TOUCHPAD);
    CHECK(app->osk);
    pad(PAD_DOWN);
    clean = picture_hash();
    frames(8, PAD_CROSS, 0, NULL);
    frames(40, 0, 0, "23_keyboard.png");
    CHECK(picture_hash() != clean);
    pad(PAD_CIRCLE);
    CHECK(!app->osk);
    printf("[test] the on-screen keyboard types: ok\n");

    /* give Square the letter M, and see it work and be remembered */
    pad(PAD_OPTIONS);
    frames(200, 0, 0, "36_menu_main.png"); /* long enough for the last message to go */
    menu_to(MI_CAT_CONTROLS, MI_BUTTONS);
    frames(3, 0, 0, "37_menu_controls.png");
    pad(PAD_CROSS);
    CHECK(app->screen == SC_BUTTONS);
    for (int k = 0; k < PB_SQUARE; k++)
        pad(PAD_DOWN);
    while ((step_line = __LINE__), app->map.target[PB_SQUARE] != PT_KEYS + CK_M)
        pad(PAD_RIGHT);
    frames(3, 0, 0, "24_buttons.png");
    pad(PAD_CIRCLE);
    pad(PAD_CIRCLE);
    CHECK(app->screen == SC_MENU && app->menu_page == MP_MAIN && app_menu_item(app) == MI_CAT_CONTROLS);
    pad(PAD_CIRCLE);
    CHECK(app->screen == SC_PLAY);
    frames(20, 0, 0, NULL);
    clean = picture_hash();
    frames(10, PAD_SQUARE, 0, NULL);
    frames(40, 0, 0, NULL);
    CHECK(picture_hash() != clean);
    app->map.target[PB_SQUARE] = 0;
    play_buttons_load(app);
    CHECK(app->map.target[PB_SQUARE] == PT_KEYS + CK_M);
    printf("[test] controller buttons are changed and kept per game: ok\n");

    /* the curved television */
    app->set.picture = 3;
    frames(5, 0, 0, "25_television.png");
    app->set.picture = 0;

    /* extras from the library: instructions, cheats, a map */
    key(K_F8, 0);
    key(K_TAB, 0);
    if (app->query.text[0])
        key(K_ESC, 0);
    CHECK(app->tab == TAB_LIBRARY);
    app->query.everything = true;
    app->query.category = 0;
    type("manic miner");
    i = 0;
    while ((step_line = __LINE__), i < app->result_count && db_get(app->db, app->results[i])->number != 3012)
        i++;
    while ((step_line = __LINE__), app->lib_row < i)
        key(K_DOWN, 0);
    pad(PAD_TOUCHPAD);
    frames(30, 0, 0, "26_instructions.png");
    CHECK(app->screen == SC_EXTRAS && app->extras.ready && app->extras.line_count > 30);
    key(K_ENTER, 0);
    key(K_DOWN, 0);
    CHECK(app->extras.focus && app->extras.scroll == 1);
    key(K_ESC, 0);
    int r = 0;
    while ((step_line = __LINE__), app->extras.file[r].kind != DB_EX_CHEATS)
        r++;
    while ((step_line = __LINE__), app->extras.row < r)
        key(K_DOWN, 0);
    frames(20, 0, 0, "27_cheats_library.png");
    CHECK(app->extras.trainer_count == 2); /* the one that asks for a number is left out */
    while ((step_line = __LINE__), app->extras.file[app->extras.row].kind != DB_EX_MAP)
        key(K_DOWN, 0);
    frames(20, 0, 0, "28_map.png");
    CHECK(app->extras.picture && app->extras.pic_w == 1200);
    key(K_ENTER, 0);
    pad(PAD_R2);
    pad(PAD_R2);
    frames(20, 0, PAD_RIGHT, "29_map_closer.png");
    CHECK(app->extras.zoom > app->extras.fit * 2.0f && app->extras.cx > 600.0f);
    key(K_ESC, 0);
    key(K_ESC, 0);
    CHECK(app->screen == SC_HOME);
    app->query.everything = false;
    printf("[test] instructions, maps and cheat files are shown: ok\n");

    /* cheats on a running game: your own file, known by its name */
    snprintf(path, sizeof(path), "%s/roms", argv[1]);
    {
        char from[600], to[700];
        snprintf(from, sizeof(from), "%s/demo/welcome.tap", argv[2]);
        snprintf(to, sizeof(to), "%s/Manic Miner.tap", path);
        FILE *in_f = fopen(from, "rb"), *out_f = fopen(to, "wb");
        CHECK(in_f && out_f);
        for (int ch; (ch = fgetc(in_f)) != EOF;)
            fputc(ch, out_f);
        fclose(in_f);
        fclose(out_f);
    }
    key(K_TAB, 0);
    CHECK(app->tab == TAB_MINE);
    while ((step_line = __LINE__), strcmp(app->mine[app->mine_row].name, "Manic Miner.tap"))
        key(K_DOWN, 0);
    CHECK(app->mine[app->mine_row].match == 3012);
    frames(80, 0, 0, "31_flow_cover.png");
    {
        int found = 0;
        for (int c = 0; c < COVER_TEXTURES; c++)
            found |= app->cover[c].image >= 0 && app->cover[c].id == 3012;
        CHECK(found);
        /* any shape of picture covers the whole case: no corner is left bare */
        static uint32_t white[400 * 400], fitted[COVER_W * COVER_H];
        static int const shapes[][2] = {{400, 100}, {100, 400}, {40, 30}};
        for (int i = 0; i < 400 * 400; i++)
            white[i] = 0xffffffffu;
        for (int k = 0; k < 3; k++) {
            covers_fit(white, shapes[k][0], shapes[k][1], fitted);
            CHECK(fitted[0] == 0xffffffffu && fitted[COVER_W - 1] == 0xffffffffu &&
                  fitted[COVER_W * (COVER_H - 1)] == 0xffffffffu && fitted[COVER_W * COVER_H - 1] == 0xffffffffu);
        }
    }
    printf("[test] a game's own cover is fetched and shown: ok\n");
    key(K_ENTER, 0);
    frames(200, 0, 0, NULL);
    CHECK(app->game_id == 3012);
    pad(PAD_OPTIONS);
    menu_to(MI_CAT_GAME, MI_EXTRAS);
    pad(PAD_CROSS);
    CHECK(app->screen == SC_EXTRAS);
    while ((step_line = __LINE__), app->extras.file[app->extras.row].kind != DB_EX_CHEATS)
        key(K_DOWN, 0);
    frames(20, 0, 0, NULL);
    key(K_ENTER, 0);
    uint8_t before0 = core_peek(40000), before1 = core_peek(40001);
    key(K_ENTER, 0);
    frames(5, 0, 0, "30_cheat_on.png");
    CHECK(app->cheat_on[0] && core_peek(40000) == 77 && core_peek(40001) == 78);
    key(K_ENTER, 0);
    frames(5, 0, 0, NULL);
    CHECK(!app->cheat_on[0] && core_peek(40000) == before0 && core_peek(40001) == before1);
    printf("[test] cheats switch on and off in a running game: ok\n");
    key(K_ESC, 0);
    key(K_ESC, 0);
    CHECK(app->screen == SC_MENU);
    pad(PAD_CIRCLE);
    pad(PAD_CIRCLE);
    CHECK(app->screen == SC_PLAY);

    /* rewind: a byte is changed twice, and holding L2 brings each earlier value back */
    {
        struct emu_status before;
        key(K_F8, 0);
        while ((step_line = __LINE__), app->mine[app->mine_row].kind != MINE_BASIC)
            key(K_UP, 0);
        key(K_ENTER, 0);
        frames(150, 0, 0, NULL);
        core_poke(8, 40000, 11);
        frames(100, 0, 0, NULL);
        core_poke(8, 40000, 22);
        frames(40, 0, 0, NULL);
        emu_status(&before);
        CHECK(before.rewind_ms >= 4000 && !before.rewinding);
        frames(9, 0, PAD_L2, "32_rewind.png"); /* a moment a frame here: past the second change only */
        emu_status(&st);
        CHECK(st.rewinding && core_peek(40000) == 11 && st.rewind_ms < before.rewind_ms);
        frames(600, 0, PAD_L2, NULL); /* far past the start: it stops at the oldest moment */
        emu_status(&st);
        CHECK(st.rewinding && st.rewind_ms == 0);
        unsigned at = st.frames;
        frames(60, 0, 0, NULL);
        emu_status(&st);
        CHECK(!st.rewinding && st.frames >= at + 50);
        frames(5, 0, 0, NULL);
        printf("[test] rewind goes back, stops at the oldest moment and carries on: ok\n");
    }

    /* the shelf's filters, and a stick put in and taken out */
    {
        char usb[512], from[600], to[700];
        key(K_F8, 0);
        CHECK(app->tab == TAB_MINE);
        if (app->set.view)
            key(K_F3, 0);
        int all = app->mine_count;
        key(K_F2, 0);
        CHECK(app->set.filter == FILTER_FAVOURITES && app->mine_count >= 1 && app->mine_count < all);
        for (int i = 0; i < app->mine_count; i++)
            CHECK(app->mine[i].favourite);
        frames(40, 0, 0, "33_favourites.png");
        key(K_F2, 0);
        CHECK(app->set.filter == FILTER_RECENT && app->mine_count >= 2);
        frames(40, 0, 0, "34_recent.png");
        char first[256];
        snprintf(first, sizeof(first), "%s", app->mine[1].name);
        key(K_RIGHT, 0);
        CHECK(app->mine_row == 1);
        key(K_ENTER, 0); /* playing the second makes it the newest */
        frames(60, 0, 0, NULL);
        key(K_F8, 0);
        CHECK(!strcmp(app->mine[0].name, first));
        key(K_F2, 0);
        CHECK(app->set.filter == FILTER_ALL && app->mine_count == all);
        printf("[test] favourites and recently played filter the shelf: ok\n");

        snprintf(usb, sizeof(usb), "%s/usb0", argv[1]);
        mkdir(usb, 0777);
        snprintf(usb, sizeof(usb), "%s/usb0/Furry5ZX", argv[1]);
        mkdir(usb, 0777);
        snprintf(from, sizeof(from), "%s/demo/welcome.tap", argv[2]);
        snprintf(to, sizeof(to), "%s/Stick Game.tap", usb);
        FILE *in_f = fopen(from, "rb"), *out_f = fopen(to, "wb");
        CHECK(in_f && out_f);
        for (int ch; (ch = fgetc(in_f)) != EOF;)
            fputc(ch, out_f);
        fclose(in_f);
        fclose(out_f);
        frames(130, 0, 0, NULL);
        CHECK(app->mine_count == all + 1);
        while ((step_line = __LINE__), app->mine[app->mine_row].kind != MINE_USB)
            key(K_RIGHT, 0);
        frames(40, 0, 0, "35_usb.png");
        key(K_ENTER, 0);
        frames(100, 0, 0, NULL);
        emu_status(&st);
        CHECK(st.load_result == 2);
        key(K_F8, 0);
        CHECK(!remove(to) && !rmdir(usb));
        frames(130, 0, 0, NULL);
        CHECK(app->mine_count == all);
        printf("[test] games on a USB stick appear, play, and leave with the stick: ok\n");
    }

    /* import: games anywhere on a stick are copied in, once */
    {
        char usb[512], deep[600], to[800];
        CHECK(app->screen == SC_HOME && app->tab == TAB_MINE);
        int all = app->mine_count;
        snprintf(usb, sizeof(usb), "%s/usb0", argv[1]);
        rmdir(usb); /* left, empty, by the shelf test */
        pad(PAD_L1); /* no stick yet */
        frames(5, 0, 0, NULL);
        struct import_status s;
        import_status(&s);
        CHECK(app->popup == POP_IMPORT && s.done && !s.drives);
        pad(PAD_CROSS);
        CHECK(app->popup == POP_NONE);
        snprintf(usb, sizeof(usb), "%s/usb1", argv[1]);
        mkdir(usb, 0777);
        snprintf(deep, sizeof(deep), "%s/Old games", usb);
        mkdir(deep, 0777);
        snprintf(deep, sizeof(deep), "%s/Old games/more", usb);
        mkdir(deep, 0777);
        write_file(usb, "Top Level.tap", "one");
        write_file(deep, "Buried.z80", "two");
        write_file(deep, "photo.jpg", "not a game");
        write_file(deep, "other console.rom", "not ours");
        write_file(deep, "holiday.zip", "not even a zip");
        snprintf(to, sizeof(to), "cp '%s' '%s/Zipped.zip'", fake_net_game_file, deep);
        CHECK(!system(to));
        key(0x43, 0); /* F10 */
        frames(5, 0, 0, "39_import.png");
        import_status(&s);
        CHECK(app->popup == POP_IMPORT && s.done && s.drives == 1 && s.found == 3 && s.copied == 3 && !s.failed);
        CHECK(app->mine_count == all + 3);
        pad(PAD_CROSS);
        pad(PAD_L1); /* again: nothing is copied twice */
        frames(5, 0, 0, NULL);
        import_status(&s);
        CHECK(s.found == 3 && !s.copied && s.had == 3 && app->mine_count == all + 3);
        pad(PAD_CIRCLE);
        write_file(usb, "Top Level.tap", "a different one");
        pad(PAD_L1);
        frames(5, 0, 0, NULL);
        import_status(&s);
        CHECK(s.copied == 1 && s.had == 2);
        snprintf(to, sizeof(to), "%s/roms/Top Level (2).tap", argv[1]);
        CHECK(!access(to, F_OK));
        pad(PAD_CROSS);
        /* and from the menu */
        pad(PAD_OPTIONS);
        menu_to(MI_IMPORT, MI_IMPORT);
        frames(3, 0, 0, "40_menu_import.png");
        pad(PAD_CROSS);
        CHECK(app->screen == SC_HOME && app->popup == POP_IMPORT);
        frames(5, 0, 0, NULL);
        pad(PAD_CROSS);
        CHECK(app->popup == POP_NONE);
        printf("[test] games are imported from anywhere on a stick, once each: ok\n");
    }

    /* a downloaded game is deleted from the shelf, after asking; your own files are not */
    {
        char dir[512], one[300];
        CHECK(app->screen == SC_HOME && app->tab == TAB_MINE);
        snprintf(dir, sizeof(dir), "%s/downloads", argv[1]);
        int files = count_files(dir, one, sizeof(one)), all = app->mine_count;
        CHECK(files >= 1);
        snprintf(one, sizeof(one), "%s/downloads/Unwanted [1 m48].tap", argv[1]);
        FILE *extra = fopen(one, "wb");
        CHECK(extra);
        fputs("x", extra);
        fclose(extra);
        key(K_TAB, 0);
        key(K_TAB, 0); /* look again */
        CHECK(app->mine_count == all + 1);
        while ((step_line = __LINE__), app->mine[app->mine_row].kind != MINE_FILE)
            key(K_RIGHT, 0);
        pad(PAD_TRIANGLE);
        CHECK(app->popup == POP_NONE && strstr(app->toast, "Only downloaded"));
        while ((step_line = __LINE__), strcmp(app->mine[app->mine_row].name, "Unwanted [1 m48].tap"))
            key(K_RIGHT, 0);
        pad(PAD_TRIANGLE);
        CHECK(app->popup == POP_DELETE);
        frames(40, 0, 0, "38_delete.png");
        pad(PAD_CIRCLE); /* keep it */
        CHECK(app->popup == POP_NONE && app->mine_count == all + 1 && !access(one, F_OK));
        key(0x4c, 0); /* the Delete key */
        CHECK(app->popup == POP_DELETE);
        pad(PAD_CROSS);
        CHECK(app->popup == POP_NONE && app->mine_count == all && access(one, F_OK));
        CHECK(app->mine_row < app->mine_count && count_files(dir, one, sizeof(one)) == files);
        printf("[test] a downloaded game is deleted after asking: ok\n");
    }

    /* machine, picture, guide, exit */
    key(K_F8, 0);
    pad(PAD_OPTIONS);
    menu_to(MI_CAT_TAPE, MI_MACHINE);
    pad(PAD_RIGHT); /* Automatic -> 48K -> 128K */
    pad(PAD_RIGHT);
    frames(3, 0, 0, "16_machine.png");
    pad(PAD_CIRCLE);
    pad(PAD_CIRCLE);
    CHECK(app->set.model == 128 && app->screen == SC_HOME);
    /* a chosen machine is used for loading: the downloaded 48K game and your own files */
    while ((step_line = __LINE__), app->mine[app->mine_row].kind != MINE_DOWNLOAD)
        key(K_DOWN, 0);
    CHECK(app->mine[app->mine_row].model == 48);
    key(K_ENTER, 0);
    frames(200, 0, 0, "16_128.png");
    emu_status(&st);
    CHECK(st.load_result == 2 && st.model == 128);
    key(K_F8, 0);
    while ((step_line = __LINE__), app->mine[app->mine_row].kind != MINE_WELCOME)
        key(K_UP, 0);
    key(K_ENTER, 0);
    frames(100, 0, 0, NULL);
    emu_status(&st);
    CHECK(st.load_result == 2 && st.model == 128);
    printf("[test] the chosen machine is kept when loading: ok\n");
    pad(PAD_OPTIONS);
    menu_to(MI_CAT_DISPLAY, MI_WELCOME);
    pad(PAD_RIGHT); /* no welcome program next time */
    frames(3, 0, 0, "18_menu_welcome.png");
    CHECK(!app->set.welcome);
    pad(PAD_CIRCLE);
    menu_to(MI_CAT_CONTROLS, MI_KEYS);
    pad(PAD_CROSS);
    frames(3, 0, 0, "17_guide.png");
    pad(PAD_CIRCLE);
    pad(PAD_CIRCLE);
    menu_to(MI_EXIT, MI_EXIT);
    pad(PAD_CROSS);
    CHECK(app_wants_exit(app));
    app_shutdown(app);
    snprintf(path, sizeof(path), "%s/config/settings.txt", argv[1]);
    FILE *f = fopen(path, "r");
    char saved[300] = {0};
    CHECK(f && fread(saved, 1, sizeof(saved) - 1, f) > 0);
    fclose(f);
    CHECK(strstr(saved, "machine 128") && strstr(saved, "sort 1") && strstr(saved, "welcome 0"));
    snprintf(path, sizeof(path), "%s/config/favourites.txt", argv[1]);
    CHECK((f = fopen(path, "r")) != NULL);
    memset(saved, 0, sizeof(saved));
    CHECK(fread(saved, 1, sizeof(saved) - 1, f) > 0 && !strncmp(saved, "db:", 3));
    fclose(f);
    printf("[test] settings and favourites are saved: ok\n");
    app = app_create(&env);
    CHECK(app);
    frames(120, 0, 0, NULL);
    CHECK(app->screen == SC_HOME && !app->at_welcome);
    app_shutdown(app);
    printf("[test] with the welcome turned off it starts at your games: ok\n");
    printf("SHOTS_OK\n");
    return 0;
}
