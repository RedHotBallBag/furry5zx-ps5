/*
 * The core only asks the games database for a hint when loading a file. The database comes in a
 * later build as part of our own front end, so here it never finds anything.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

typedef struct zxdb {
    char *tok;
    char *ids[9];
} zxdb;

static inline zxdb zxdb_free(zxdb z) { (void)z; zxdb none = {0}; return none; }
static inline zxdb zxdb_search(const char *id, int many) { (void)id; (void)many; zxdb none = {0}; return none; }
static inline zxdb zxdb_dup(zxdb z) { return z; }
static inline int zxdb_model(zxdb z) { (void)z; return 0; }
const char *zxdb_url2(const char *id) { (void)id; return 0; }
char *zxdb_download2(const char *id, int *len) { (void)id; *len = 0; return 0; }
