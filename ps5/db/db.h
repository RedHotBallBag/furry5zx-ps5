/*
 * The games database: Spectral's trimmed copy of ZXDB, one block of text per title.
 * Database: ZXDB (github.com/zxdb/ZXDB), Open Database License.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Why a title can or cannot be downloaded. */
enum db_state {
    DB_PLAYABLE,  /* has a file we can run that may be downloaded */
    DB_DENIED,    /* the owner does not allow distribution, or still sells it */
    DB_NO_FILE,   /* nothing we can run is held */
};

struct db_entry {
    char const *id, *title, *alias, *publisher, *genre, *tags, *machine;
    char *lines;     /* the authors and file lines that follow, or NULL */
    uint32_t number; /* the id as a number */
    uint16_t year;   /* 0 if unknown */
    uint16_t model;  /* 16, 48, 128, 200, 210, 300, or 0 */
    float score;     /* out of ten, 0 if unrated */
    uint8_t category;
    uint8_t state;   /* enum db_state */
};

enum db_sort { DB_BY_TITLE, DB_BY_SCORE, DB_BY_YEAR, DB_SORTS };

struct db_query {
    char text[64];      /* matched against title, other title and publisher */
    int category;       /* 0 all */
    enum db_sort sort;
    bool everything;    /* also list titles that cannot be downloaded */
};

struct db;

/* progress (0..100) may be NULL; it is written as loading goes. */
struct db *db_load(char const *path, volatile int *progress);
void db_free(struct db *d);
int db_count(struct db const *d);
int db_playable(struct db const *d);
struct db_entry const *db_get(struct db const *d, int index);
/* Index of the title with this id, or -1. */
int db_find(struct db const *d, uint32_t number);

int db_category_count(struct db const *d);
char const *db_category_name(struct db const *d, int category); /* 0 is "All genres" */

/* Fills out (room for db_count) with matching indices in order; returns how many. */
int db_search(struct db const *d, struct db_query const *q, int *out);

/*
 * The best file to download: its path on the server ("/pub/..." or "/zxdb/...") and the file name.
 * False if none may be downloaded.
 */
bool db_download(struct db const *d, int index, char *path, size_t cap);
/* The path of a loading (or failing that running) screen in .scr form. */
bool db_screen(struct db const *d, int index, char *path, size_t cap);
/* Things held about a title besides the game itself, in the order they are listed. */
enum db_extra_kind { DB_EX_INSTRUCTIONS = 1, DB_EX_CHEATS, DB_EX_MAP, DB_EX_LOADING, DB_EX_RUNNING, DB_EX_COVER };
struct db_extra {
    uint8_t kind;
    char path[300]; /* on the server */
};
int db_extras(struct db const *d, int index, struct db_extra *out, int max);
/* The title a file of one's own is named after ("Manic Miner (1983).tzx"), or -1. */
int db_match(struct db const *d, char const *filename);
/* "Matthew Smith, Roger Tissyman", or "". */
void db_authors(struct db const *d, int index, char *out, size_t cap);
