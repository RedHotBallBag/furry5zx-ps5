/*
 * Loads the real database and checks counts, search, sorting and the choice of files.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../ps5/db/db.h"

static int failures;

static void
check(int ok, char const *what)
{
    printf("[test] database: %s: %s\n", what, ok ? "ok" : "FAILED");
    failures += !ok;
}

int
main(int argc, char **argv)
{
    if (argc < 2)
        return 2;
    clock_t t0 = clock();
    volatile int progress = 0;
    struct db *d = db_load(argv[1], &progress);
    check(d != NULL, "loads");
    if (!d)
        return 1;
    printf("[test] database: %d titles, %d playable, %d genres, %.0f ms\n", db_count(d), db_playable(d),
           db_category_count(d) - 1, (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC);
    check(db_count(d) > 20000 && db_playable(d) > 15000 && db_playable(d) < db_count(d) && progress == 100,
          "plausible counts");
    for (int c = 1; c < db_category_count(d); c++)
        printf("  %s\n", db_category_name(d, c));

    int *out = malloc((size_t)db_count(d) * sizeof(int));
    struct db_query q = {.text = "manic miner", .sort = DB_BY_SCORE};
    int n = db_search(d, &q, out);
    check(n > 0, "search finds Manic Miner");
    int mm = db_find(d, 3012);
    check(mm >= 0 && !strcmp(db_get(d, mm)->title, "Manic Miner"), "find by id");
    struct db_entry const *e = db_get(d, mm);
    char path[300] = "", screen[300] = "", authors[200];
    db_authors(d, mm, authors, sizeof(authors));
    printf("  %s | %u | %s | %s | %.2f | %s | model %u | state %d\n  authors: %s\n", e->title, e->year, e->publisher,
           e->genre, e->score, e->machine, e->model, e->state, authors);
    check(e->year == 1983 && e->model == 48 && strstr(authors, "Matthew Smith"), "details parsed");
    /* Manic Miner is still for sale: it must not be offered */
    check(e->state == DB_DENIED && !db_download(d, mm, path, sizeof(path)), "a title still for sale is refused");
    check(db_screen(d, mm, screen, sizeof(screen)) && strstr(screen, ".scr"), "has a loading screen");

    memset(&q, 0, sizeof(q));
    snprintf(q.text, sizeof(q.text), "luis esteves");
    q.everything = true;
    int accented = 0;
    for (int i = 0; i < db_count(d); i++) {
        char who[200];
        db_authors(d, i, who, sizeof(who));
        accented += strstr(who, "Luis Esteves") != NULL;
    }
    check(accented > 0, "accented names are shown in plain letters");

    static struct db_extra extra[24];
    int n_extra = db_extras(d, mm, extra, 24), kinds = 0;
    for (int i = 0; i < n_extra; i++)
        kinds |= 1 << extra[i].kind;
    printf("[test] database: Manic Miner has %d extras\n", n_extra);
    check(n_extra > 3 && (kinds & (1 << DB_EX_MAP)) && (kinds & (1 << DB_EX_CHEATS)) && (kinds & (1 << DB_EX_LOADING)),
          "lists maps, cheats and screens");
    check(db_match(d, "Manic Miner (1).zip") == mm && db_match(d, "/a/b/MANIC_MINER (1983)(Bug-Byte).tzx") == mm &&
              db_match(d, "zz no such game qq.tap") < 0,
          "knows your own file by its name");

    int offered = 0, bad = 0, screens = 0;
    for (int i = 0; i < db_count(d); i++) {
        if (db_download(d, i, path, sizeof(path))) {
            offered++;
            bad += strncmp(path, "/pub/", 5) && strncmp(path, "/zxdb/", 6);
            bad += strstr(path, "/denied/") != NULL || strstr(path, ".trd") != NULL || strstr(path, ".scl") != NULL;
        }
        screens += db_screen(d, i, screen, sizeof(screen));
    }
    printf("[test] database: %d offered for download, %d with a screen\n", offered, screens);
    check(offered == db_playable(d) && !bad, "only allowed, runnable files are offered");

    memset(&q, 0, sizeof(q));
    n = db_search(d, &q, out);
    check(n == db_playable(d), "an empty search lists every playable title");
    q.sort = DB_BY_SCORE;
    db_search(d, &q, out);
    check(db_get(d, out[0])->score >= db_get(d, out[1])->score && db_get(d, out[0])->score > 7, "sorts by rating");
    for (int i = 0; i < 8; i++) {
        e = db_get(d, out[i]);
        db_download(d, out[i], path, sizeof(path));
        printf("  %.2f %s (%u) %s\n", e->score, e->title, e->year, path);
    }
    q.category = 3;
    n = db_search(d, &q, out);
    check(n > 0 && db_get(d, out[0])->category == 3, "filters by genre");
    free(out);
    db_free(d);
    return failures != 0;
}
