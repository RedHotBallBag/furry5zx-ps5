/*
 * Format (one title): "id|year|title|alias|publisher|Xnn,machine|score|NNgenre|#tag#tag", then
 * "@Rname@Rname" for the authors and one "/path|release|type|label" line for each file.
 * The choice of file follows zxdb_url() in Spectral (r-lyeh), public domain.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "db.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_CATEGORIES 40

struct db {
    char *text;
    struct db_entry *entry;
    int count, playable;
    char category[MAX_CATEGORIES][32];
    int categories;
};

/* ------------------------------------------------------------ file lines */

enum { TYPE_LOADING_SCREEN = 1, TYPE_RUNNING_SCREEN = 2, TYPE_TAPE = 8, TYPE_SNAPSHOT = 10, TYPE_DISK = 11,
       TYPE_ROM = 17, TYPE_BUGFIX = 22 };

struct file_line {
    char const *path;
    size_t len; /* of the path */
    int release, type;
};

/* Walks the lines of an entry; false at the end (the next title starts with a digit). */
static bool
next_file(char const **at, struct file_line *f)
{
    char const *line = *at;
    while (line && (line[0] == '/' || line[0] == '@')) {
        char const *bar = strchr(line, '|');
        char const *next = line + strlen(line) + 1;
        if (line[0] == '/' && bar) {
            f->path = line;
            f->len = (size_t)(bar - line);
            f->release = atoi(bar + 1);
            char const *second = strchr(bar + 1, '|');
            f->type = second ? atoi(second + 1) : 0;
            *at = next;
            return true;
        }
        line = next;
    }
    return false;
}

static bool
ends_with(char const *s, size_t len, char const *tail)
{
    size_t n = strlen(tail);
    if (n > len)
        return false;
    for (size_t i = 0; i < n; i++)
        if (tolower((unsigned char)s[len - n + i]) != tail[i])
            return false;
    return true;
}

/* A file we may fetch: held on the site, not in the denied area. */
static bool
fetchable(struct file_line const *f)
{
    return !strncmp(f->path, "/pub/", 5) || !strncmp(f->path, "/zxdb/", 6);
}

/* How much we would like to run this file; 0 means not at all. */
static int
file_rank(struct file_line const *f)
{
    static char const *const kinds[] = {".tap", ".tzx", ".pzx", ".z80", ".sna", ".szx", ".rom", ".dsk", ".csw"};
    int kind = -1;
    char with_zip[16];
    if (!fetchable(f))
        return 0;
    for (int i = 0; i < 9 && kind < 0; i++) {
        snprintf(with_zip, sizeof(with_zip), "%s.zip", kinds[i]);
        if (ends_with(f->path, f->len, kinds[i]) || ends_with(f->path, f->len, with_zip))
            kind = i;
    }
    if (kind < 0) /* TR-DOS, DISCiPLE and others we cannot run */
        return 0;
    int rank;
    switch (f->type) {
    case TYPE_DISK: rank = 60; break;
    case TYPE_BUGFIX: rank = 50; break;
    case TYPE_TAPE: rank = 40; break;
    case TYPE_ROM: rank = 30; break;
    case TYPE_SNAPSHOT: rank = 20; break;
    default: return 0;
    }
    if (kind == 2) rank += 3;      /* pzx */
    else if (kind == 1) rank += 2; /* tzx */
    return rank * 100 - (f->release > 99 ? 99 : f->release); /* the first release wins a tie */
}

/* ---------------------------------------------------------------- load */

/* A plain letter for each of U+00C0..U+017F. */
static char const plain_letters[] =
    "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTs"
    "aaaaaaaceeeeiiiidnooooo/ouuuuyty"
    "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGg"
    "GgGgHhHhIiIiIiIiIiIiJjKk?LlLlLlL"
    "lLlNnNnNn?NnOoOoOoOoRrRrRrSsSsSs"
    "SsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";

static int
category_of(struct db *d, char const *genre)
{
    char name[32];
    size_t n = strcspn(genre, ":");
    if (!n)
        return 0;
    if (n >= sizeof(name))
        n = sizeof(name) - 1;
    memcpy(name, genre, n);
    name[n] = 0;
    for (int i = 1; i < d->categories; i++)
        if (!strcmp(d->category[i], name))
            return i;
    if (d->categories >= MAX_CATEGORIES)
        return 0;
    strcpy(d->category[d->categories], name);
    return d->categories++;
}

static uint16_t
model_of(char const *m)
{
    if (strstr(m, "Pentagon") || strstr(m, "Scorpion")) return 0;
    if (strstr(m, "+3")) return 300;
    if (strstr(m, "+2A") || strstr(m, "+2B")) return 210;
    if (strstr(m, "+2")) return 200;
    if (strstr(m, "128")) return 128; /* also 48K/128K */
    if (strstr(m, "48")) return 48;
    if (strstr(m, "16")) return 16;
    return 0;
}

/* Cuts the next '|' field off. */
static char *
field(char **at)
{
    char *s = *at;
    char *bar = strchr(s, '|');
    if (bar) {
        *bar = 0;
        *at = bar + 1;
    } else {
        *at = s + strlen(s);
    }
    return s;
}

static void
parse_entry(struct db *d, struct db_entry *e, char *header, char *lines)
{
    char *at = header;
    memset(e, 0, sizeof(*e));
    e->id = field(&at);
    e->number = (uint32_t)strtoul(e->id, NULL, 10);
    int year = atoi(field(&at));
    e->year = (uint16_t)(year > 1970 && year < 2100 ? year : 0); /* 9999 means unknown */
    e->title = field(&at);
    e->alias = field(&at);
    e->publisher = field(&at);
    char *machine = field(&at);
    e->score = (float)atof(field(&at));
    char const *genre = field(&at);
    e->tags = field(&at);
    char const avail = machine[0];
    char *comma = strchr(machine, ',');
    e->machine = comma ? comma + 1 : "";
    e->model = model_of(e->machine);
    while (isdigit((unsigned char)*genre))
        genre++;
    e->genre = genre;
    e->category = (uint8_t)category_of(d, genre);
    e->lines = lines;

    e->state = DB_NO_FILE;
    char const *walk = lines;
    struct file_line f;
    bool denied_file = false, runnable = false;
    while (next_file(&walk, &f)) {
        denied_file |= !strncmp(f.path, "/denied/", 8) &&
                       (f.type == TYPE_TAPE || f.type == TYPE_SNAPSHOT || f.type == TYPE_DISK);
        runnable |= file_rank(&f) > 0;
    }
    if (avail == 'D' || avail == 'S') /* distribution denied, or still for sale */
        e->state = DB_DENIED;
    else if (runnable)
        e->state = DB_PLAYABLE;
    else if (denied_file)
        e->state = DB_DENIED;
}

static int
categories_by_name(void const *a, void const *b)
{
    return strcmp((char const *)a, (char const *)b);
}

struct db *
db_load(char const *path, volatile int *progress)
{
    FILE *f = fopen(path, "rb");
    long size;
    if (!f)
        return NULL;
    if (fseek(f, 0, SEEK_END) || (size = ftell(f)) <= 0 || size > (64 << 20) || fseek(f, 0, SEEK_SET)) {
        fclose(f);
        return NULL;
    }
    struct db *d = calloc(1, sizeof(*d));
    d->text = calloc(1, (size_t)size + 2);
    size_t got = 0;
    while (d->text && got < (size_t)size) {
        size_t n = fread(d->text + got, 1, (size_t)size - got > 262144 ? 262144 : (size_t)size - got, f);
        if (!n)
            break;
        got += n;
        if (progress)
            *progress = (int)(got * 40 / (size_t)size);
    }
    fclose(f);
    if (!d->text || got != (size_t)size) {
        db_free(d);
        return NULL;
    }
    /* drop carriage returns and blank lines, so an entry's lines sit next to each other */
    size_t kept = 0;
    bool file_line = false; /* file lines name files on the server and must stay as they are */
    for (size_t i = 0; i < (size_t)size; i++) {
        char c = d->text[i];
        if (c == '\r' || (c == '\n' && (!kept || d->text[kept - 1] == '\n')))
            continue;
        if (!kept || d->text[kept - 1] == '\n')
            file_line = c == '/';
        unsigned char lead = (unsigned char)c, next = (unsigned char)d->text[i + 1];
        if (!file_line && lead >= 0xc3 && lead <= 0xc5 && (next & 0xc0) == 0x80) {
            c = plain_letters[(((lead & 0x1f) << 6) | (next & 0x3f)) - 0xc0];
            i++;
        }
        d->text[kept++] = c;
    }
    d->text[kept] = d->text[kept + 1] = 0;
    /* count: an entry starts at a line that begins with a digit */
    int count = 0;
    for (char *p = d->text; p && *p; p = strchr(p, '\n'), p = p ? p + 1 : NULL)
        count += isdigit((unsigned char)*p) != 0;
    d->entry = calloc((size_t)count + 1, sizeof(*d->entry));
    d->categories = 1;
    strcpy(d->category[0], "All genres");
    if (!d->entry) {
        db_free(d);
        return NULL;
    }
    /* cut every line, then parse each header with the lines that follow it */
    char *end = d->text + kept;
    for (char *p = d->text; p < end; p++)
        if (*p == '\n')
            *p = 0;
    char *p = d->text;
    while (p < end && d->count < count) {
        char *header = p, *lines = NULL;
        p += strlen(p) + 1;
        if (!isdigit((unsigned char)*header))
            continue;
        while (p < end && (*p == '@' || *p == '/')) {
            if (!lines)
                lines = p;
            p += strlen(p) + 1;
        }
        parse_entry(d, &d->entry[d->count], header, lines);
        d->playable += d->entry[d->count].state == DB_PLAYABLE;
        d->count++;
        if (progress && !(d->count & 1023))
            *progress = 40 + d->count * 60 / count;
    }
    /* genres in alphabetical order */
    char sorted[MAX_CATEGORIES][32];
    memcpy(sorted, d->category, sizeof(sorted));
    qsort(sorted + 1, (size_t)d->categories - 1, sizeof(sorted[0]), categories_by_name);
    uint8_t renumber[MAX_CATEGORIES] = {0};
    for (int i = 1; i < d->categories; i++)
        for (int k = 1; k < d->categories; k++)
            if (!strcmp(d->category[i], sorted[k]))
                renumber[i] = (uint8_t)k;
    for (int i = 0; i < d->count; i++)
        d->entry[i].category = renumber[d->entry[i].category];
    memcpy(d->category, sorted, sizeof(sorted));
    if (progress)
        *progress = 100;
    return d;
}

void
db_free(struct db *d)
{
    if (!d)
        return;
    free(d->entry);
    free(d->text);
    free(d);
}

int db_count(struct db const *d) { return d->count; }
int db_playable(struct db const *d) { return d->playable; }
struct db_entry const *db_get(struct db const *d, int i) { return i >= 0 && i < d->count ? &d->entry[i] : NULL; }
int db_category_count(struct db const *d) { return d->categories; }
char const *db_category_name(struct db const *d, int c) { return c >= 0 && c < d->categories ? d->category[c] : ""; }

int
db_find(struct db const *d, uint32_t number)
{
    for (int i = 0; i < d->count; i++)
        if (d->entry[i].number == number)
            return i;
    return -1;
}

/* ---------------------------------------------------------------- search */

static bool
contains(char const *haystack, char const *needle)
{
    for (; *haystack; haystack++) {
        char const *h = haystack, *n = needle;
        while (*n && tolower((unsigned char)*h) == tolower((unsigned char)*n))
            h++, n++;
        if (!*n)
            return true;
    }
    return !*needle;
}

static int
title_order(struct db_entry const *a, struct db_entry const *b)
{
    char const *x = a->title, *y = b->title;
    while (*x && tolower((unsigned char)*x) == tolower((unsigned char)*y))
        x++, y++;
    int c = tolower((unsigned char)*x) - tolower((unsigned char)*y);
    return c ? c : (int)a->number - (int)b->number;
}

static struct db const *g_sort_db; /* qsort has no context argument everywhere */
static enum db_sort g_sort_by;
static int g_demo_category;

static int
order(void const *x, void const *y)
{
    struct db_entry const *a = &g_sort_db->entry[*(int const *)x], *b = &g_sort_db->entry[*(int const *)y];
    /* by rating, demos go after everything else: a handful of votes gives many of them ten out of ten */
    if (g_sort_by == DB_BY_SCORE) {
        int x_demo = a->category == g_demo_category, y_demo = b->category == g_demo_category;
        if (x_demo != y_demo)
            return x_demo - y_demo;
    }
    if (g_sort_by == DB_BY_SCORE && a->score != b->score)
        return a->score < b->score ? 1 : -1;
    if (g_sort_by == DB_BY_YEAR && a->year != b->year)
        return (int)b->year - (int)a->year;
    return title_order(a, b);
}

int
db_search(struct db const *d, struct db_query const *q, int *out)
{
    int n = 0;
    for (int i = 0; i < d->count; i++) {
        struct db_entry const *e = &d->entry[i];
        if (!q->everything && e->state != DB_PLAYABLE)
            continue;
        if (q->category && e->category != q->category)
            continue;
        if (q->text[0] && !contains(e->title, q->text) && !contains(e->alias, q->text) && !contains(e->publisher, q->text))
            continue;
        out[n++] = i;
    }
    g_sort_db = d;
    g_sort_by = q->sort;
    g_demo_category = -1;
    for (int c = 1; c < d->categories; c++)
        if (!strcmp(d->category[c], "Demoscene"))
            g_demo_category = c;
    qsort(out, (size_t)n, sizeof(*out), order);
    return n;
}

/* --------------------------------------------------------------- details */

bool
db_download(struct db const *d, int index, char *path, size_t cap)
{
    struct db_entry const *e = db_get(d, index);
    if (!e || e->state != DB_PLAYABLE)
        return false;
    char const *walk = e->lines;
    struct file_line f, best = {0};
    int best_rank = 0;
    while (next_file(&walk, &f)) {
        int r = file_rank(&f);
        if (r > best_rank) {
            best_rank = r;
            best = f;
        }
    }
    if (!best_rank || best.len >= cap)
        return false;
    memcpy(path, best.path, best.len);
    path[best.len] = 0;
    return true;
}

bool
db_screen(struct db const *d, int index, char *path, size_t cap)
{
    struct db_entry const *e = db_get(d, index);
    if (!e)
        return false;
    for (int type = TYPE_LOADING_SCREEN; type <= TYPE_RUNNING_SCREEN; type++) {
        char const *walk = e->lines;
        struct file_line f;
        while (next_file(&walk, &f))
            if (f.type == type && fetchable(&f) && ends_with(f.path, f.len, ".scr") && f.len < cap) {
                memcpy(path, f.path, f.len);
                path[f.len] = 0;
                return true;
            }
    }
    return false;
}

void
db_authors(struct db const *d, int index, char *out, size_t cap)
{
    struct db_entry const *e = db_get(d, index);
    size_t len = 0;
    out[0] = 0;
    if (!e || !e->lines || e->lines[0] != '@')
        return;
    char const *p = e->lines;
    while (*p == '@') {
        p += 2; /* '@' and the role letter */
        size_t n = strcspn(p, "@(");
        if (n && len + n + 3 < cap) {
            len += (size_t)snprintf(out + len, cap - len, "%s%.*s", len ? ", " : "", (int)n, p);
        }
        p += strcspn(p, "@");
    }
}

int
db_extras(struct db const *d, int index, struct db_extra *out, int max)
{
    static struct { uint8_t kind, type; char const *ext; } const wanted[] = {
        {DB_EX_INSTRUCTIONS, 28, ".txt"}, {DB_EX_CHEATS, 74, ".pok"},
        {DB_EX_MAP, 31, ".png"}, {DB_EX_MAP, 31, ".jpg"}, {DB_EX_MAP, 31, ".gif"},
        {DB_EX_LOADING, 1, ".scr"}, {DB_EX_LOADING, 1, ".png"}, {DB_EX_LOADING, 1, ".gif"},
        {DB_EX_RUNNING, 2, ".scr"}, {DB_EX_RUNNING, 2, ".png"}, {DB_EX_RUNNING, 2, ".gif"},
        {DB_EX_COVER, 5, ".jpg"}, {DB_EX_COVER, 5, ".png"},
    };
    struct db_entry const *e = db_get(d, index);
    int n = 0;
    if (!e)
        return 0;
    for (int kind = DB_EX_INSTRUCTIONS; kind <= DB_EX_COVER; kind++) {
        int most = kind == DB_EX_MAP ? 8 : kind == DB_EX_INSTRUCTIONS || kind == DB_EX_CHEATS ? 3 : 2, had = 0;
        char const *walk = e->lines;
        struct file_line f;
        while (n < max && had < most && next_file(&walk, &f)) {
            if (!fetchable(&f) || f.len >= sizeof(out[0].path))
                continue;
            for (size_t w = 0; w < sizeof(wanted) / sizeof(wanted[0]); w++)
                if (wanted[w].kind == kind && wanted[w].type == f.type && ends_with(f.path, f.len, wanted[w].ext)) {
                    out[n].kind = (uint8_t)kind;
                    memcpy(out[n].path, f.path, f.len);
                    out[n].path[f.len] = 0;
                    n++;
                    had++;
                    break;
                }
        }
    }
    return n;
}

/* Letters and digits only, in small letters; stops at a bracket. */
static void
plain_name(char const *in, char *out, size_t cap)
{
    size_t n = 0;
    for (; *in && *in != '(' && *in != '[' && n + 1 < cap; in++)
        if (isalnum((unsigned char)*in))
            out[n++] = (char)tolower((unsigned char)*in);
    out[n] = 0;
}

int
db_match(struct db const *d, char const *filename)
{
    char want[96], have[96], stem[200];
    char const *base = strrchr(filename, '/');
    snprintf(stem, sizeof(stem), "%s", base ? base + 1 : filename);
    for (int pass = 0; pass < 2; pass++) { /* ".tzx.zip" */
        char *dot = strrchr(stem, '.');
        if (dot && strlen(dot) <= 5 && !strchr(dot, ' '))
            *dot = 0;
    }
    plain_name(stem, want, sizeof(want));
    if (strlen(want) < 3)
        return -1;
    int best = -1;
    for (int i = 0; i < d->count; i++) {
        plain_name(d->entry[i].title, have, sizeof(have));
        if (!strcmp(want, have) && (best < 0 || d->entry[i].score > d->entry[best].score))
            best = i;
    }
    return best;
}
