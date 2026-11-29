/*
 * Downloads in the background: one game at a time, and the loading screen of the title in view.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SCREEN_BYTES 6912 /* a Spectrum screen file */

enum fetch_state { FETCH_IDLE, FETCH_BUSY, FETCH_DONE, FETCH_FAILED };

struct fetch_game {
    enum fetch_state state;
    uint32_t id;
    size_t received;
    char file[700]; /* where it was saved, when done */
    char error[160];
};

struct fetch_screen {
    enum fetch_state state;
    uint32_t id;
    uint8_t data[SCREEN_BYTES];
};

/* cache_dir holds the screens. threaded false: nothing happens until fetch_tick() (tests). */
void fetch_start(char const *cache_dir, void (*log)(char const *fmt, ...), bool threaded);
void fetch_tick(void);
void fetch_stop(void);

/*
 * Saves `server_path` ("/pub/..." or "/zxdb/...") as `dest`. A title already there is not fetched
 * again. Ignored while another game is downloading.
 */
void fetch_request_game(uint32_t id, char const *server_path, char const *dest);
void fetch_game_status(struct fetch_game *out);
void fetch_game_clear(void); /* forget a finished or failed download */

/* Asks for a title's screen; only the latest request counts. */
void fetch_request_screen(uint32_t id, char const *server_path);
void fetch_screen_status(struct fetch_screen *out);

/* One more file (instructions, a map...), saved as dest; only the latest request counts. */
struct fetch_file {
    enum fetch_state state;
    char dest[700];
    char error[160];
};
void fetch_request_file(char const *server_path, char const *dest);
void fetch_file_status(struct fetch_file *out);

/* "/pub/a b+c" -> "https://spectrumcomputing.co.uk/pub/a%20b%2Bc" */
void fetch_url(char const *server_path, char *out, size_t cap);
