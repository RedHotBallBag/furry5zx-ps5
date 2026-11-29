/*
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "fetch.h"
#include "net.h"

#include <ctype.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define SERVER "https://spectrumcomputing.co.uk"
#define MAX_GAME (8u << 20)

static struct {
    pthread_mutex_t lock;
    pthread_t thread;
    bool threaded;
    atomic_bool quit;
    void (*log)(char const *fmt, ...);
    char cache[300];

    struct fetch_game game;
    char game_path[600];
    bool game_waiting;
    volatile size_t received;

    struct fetch_screen screen;
    char screen_path[600];
    bool screen_waiting;

    struct fetch_file file;
    char file_path[600];
    bool file_waiting;
} g = {.lock = PTHREAD_MUTEX_INITIALIZER};

void
fetch_url(char const *path, char *out, size_t cap)
{
    size_t n = (size_t)snprintf(out, cap, "%s", SERVER);
    for (; *path && n + 4 < cap; path++) {
        unsigned char c = (unsigned char)*path;
        if (isalnum(c) || strchr("/-_.~()'!,", c))
            out[n++] = (char)c;
        else
            n += (size_t)snprintf(out + n, cap - n, "%%%02X", c);
    }
    out[n < cap ? n : cap - 1] = 0;
}

/* Written beside the target and renamed, so a half-written file is never loaded. */
static bool
save(char const *dest, uint8_t const *data, size_t len)
{
    char tmp[720];
    snprintf(tmp, sizeof(tmp), "%s.part", dest);
    FILE *f = fopen(tmp, "wb");
    if (!f)
        return false;
    bool ok = fwrite(data, 1, len, f) == len;
    ok = !fclose(f) && ok;
    if (ok)
        ok = !rename(tmp, dest);
    if (!ok)
        remove(tmp);
    return ok;
}

static void
do_game(void)
{
    char path[600], dest[700], url[1200], error[160] = "";
    uint32_t id;
    pthread_mutex_lock(&g.lock);
    memcpy(path, g.game_path, sizeof(path));
    memcpy(dest, g.game.file, sizeof(dest));
    id = g.game.id;
    g.game_waiting = false;
    pthread_mutex_unlock(&g.lock);

    struct stat st;
    bool ok = !stat(dest, &st) && st.st_size > 0;
    if (!ok) {
        uint8_t *data = NULL;
        size_t len = 0;
        fetch_url(path, url, sizeof(url));
        g.log("download %u: %s", id, url);
        int status = net_get(url, MAX_GAME, &data, &len, &g.received, error, sizeof(error));
        if (status == 200 && len > 0 && data[0] == '<') {
            snprintf(error, sizeof(error), "the server sent a web page instead of the file");
        } else if (status == 200) {
            ok = save(dest, data, len);
            if (!ok)
                snprintf(error, sizeof(error), "could not save the file");
        }
        free(data);
        g.log("download %u: %s (%zu bytes)", id, ok ? "saved" : error, len);
    }
    pthread_mutex_lock(&g.lock);
    g.game.state = ok ? FETCH_DONE : FETCH_FAILED;
    snprintf(g.game.error, sizeof(g.game.error), "%s", error);
    pthread_mutex_unlock(&g.lock);
}

static void
do_screen(void)
{
    char path[600], file[400], url[1200], error[160] = "";
    static uint8_t pixels[SCREEN_BYTES];
    uint32_t id;
    pthread_mutex_lock(&g.lock);
    memcpy(path, g.screen_path, sizeof(path));
    id = g.screen.id;
    g.screen_waiting = false;
    pthread_mutex_unlock(&g.lock);

    snprintf(file, sizeof(file), "%s/%u.scr", g.cache, id);
    bool ok = false;
    FILE *f = fopen(file, "rb");
    if (f) {
        ok = fread(pixels, 1, SCREEN_BYTES, f) == SCREEN_BYTES;
        fclose(f);
    }
    if (!ok) {
        uint8_t *data = NULL;
        size_t len = 0;
        fetch_url(path, url, sizeof(url));
        int status = net_get(url, 65536, &data, &len, NULL, error, sizeof(error));
        if (status == 200 && len == SCREEN_BYTES) {
            memcpy(pixels, data, SCREEN_BYTES);
            save(file, data, len);
            ok = true;
        } else {
            g.log("screen %u: %s", id, error[0] ? error : "not a screen file");
        }
        free(data);
    }
    pthread_mutex_lock(&g.lock);
    if (g.screen.id == id && !g.screen_waiting) { /* still the one wanted */
        g.screen.state = ok ? FETCH_DONE : FETCH_FAILED;
        if (ok)
            memcpy(g.screen.data, pixels, SCREEN_BYTES);
    }
    pthread_mutex_unlock(&g.lock);
}

static void
do_file(void)
{
    char path[600], dest[700], url[1200], error[160] = "";
    pthread_mutex_lock(&g.lock);
    memcpy(path, g.file_path, sizeof(path));
    memcpy(dest, g.file.dest, sizeof(dest));
    g.file_waiting = false;
    pthread_mutex_unlock(&g.lock);

    struct stat st;
    bool ok = !stat(dest, &st) && st.st_size > 0;
    if (!ok) {
        uint8_t *data = NULL;
        size_t len = 0;
        fetch_url(path, url, sizeof(url));
        int status = net_get(url, MAX_GAME, &data, &len, NULL, error, sizeof(error));
        if (status == 200 && len > 1 && data[0] == '<' && data[1] == '!') {
            snprintf(error, sizeof(error), "the server sent a web page instead of the file");
        } else if (status == 200) {
            ok = save(dest, data, len);
            if (!ok)
                snprintf(error, sizeof(error), "could not save the file");
        }
        free(data);
        g.log("file %s: %s (%zu bytes)", url, ok ? "saved" : error, len);
    }
    pthread_mutex_lock(&g.lock);
    if (!g.file_waiting) { /* still the one wanted */
        g.file.state = ok ? FETCH_DONE : FETCH_FAILED;
        snprintf(g.file.error, sizeof(g.file.error), "%s", error);
    }
    pthread_mutex_unlock(&g.lock);
}

void
fetch_request_file(char const *server_path, char const *dest)
{
    pthread_mutex_lock(&g.lock);
    g.file.state = FETCH_BUSY;
    g.file.error[0] = 0;
    snprintf(g.file.dest, sizeof(g.file.dest), "%s", dest);
    snprintf(g.file_path, sizeof(g.file_path), "%s", server_path);
    g.file_waiting = true;
    pthread_mutex_unlock(&g.lock);
}

void
fetch_file_status(struct fetch_file *out)
{
    pthread_mutex_lock(&g.lock);
    *out = g.file;
    pthread_mutex_unlock(&g.lock);
}

void
fetch_tick(void)
{
    pthread_mutex_lock(&g.lock);
    bool game = g.game_waiting, file = g.file_waiting, screen = g.screen_waiting;
    pthread_mutex_unlock(&g.lock);
    if (game) /* a game someone is waiting for goes before pictures */
        do_game();
    else if (file)
        do_file();
    else if (screen)
        do_screen();
}

static void *
thread(void *arg)
{
    (void)arg;
    while (!atomic_load(&g.quit)) {
        fetch_tick();
        usleep(20 * 1000);
    }
    return NULL;
}

void
fetch_start(char const *cache_dir, void (*log)(char const *fmt, ...), bool threaded)
{
    g.log = log;
    snprintf(g.cache, sizeof(g.cache), "%s", cache_dir);
    mkdir(g.cache, 0777);
    atomic_store(&g.quit, false);
    net_start(log);
    g.threaded = false;
    if (!threaded)
        return;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 2u << 20);
    g.threaded = pthread_create(&g.thread, &attr, thread, NULL) == 0;
    pthread_attr_destroy(&attr);
}

void
fetch_stop(void)
{
    atomic_store(&g.quit, true);
    if (g.threaded) {
        net_abort();
        pthread_join(g.thread, NULL);
    }
    g.threaded = false;
}

void
fetch_request_game(uint32_t id, char const *server_path, char const *dest)
{
    pthread_mutex_lock(&g.lock);
    if (g.game.state != FETCH_BUSY) {
        g.game.state = FETCH_BUSY;
        g.game.id = id;
        g.game.error[0] = 0;
        g.received = 0;
        snprintf(g.game.file, sizeof(g.game.file), "%s", dest);
        snprintf(g.game_path, sizeof(g.game_path), "%s", server_path);
        g.game_waiting = true;
    }
    pthread_mutex_unlock(&g.lock);
}

void
fetch_game_status(struct fetch_game *out)
{
    pthread_mutex_lock(&g.lock);
    *out = g.game;
    out->received = g.received;
    pthread_mutex_unlock(&g.lock);
}

void
fetch_game_clear(void)
{
    pthread_mutex_lock(&g.lock);
    if (g.game.state != FETCH_BUSY)
        memset(&g.game, 0, sizeof(g.game));
    pthread_mutex_unlock(&g.lock);
}

void
fetch_request_screen(uint32_t id, char const *server_path)
{
    pthread_mutex_lock(&g.lock);
    g.screen.id = id;
    g.screen.state = FETCH_BUSY;
    snprintf(g.screen_path, sizeof(g.screen_path), "%s", server_path);
    g.screen_waiting = true;
    pthread_mutex_unlock(&g.lock);
}

void
fetch_screen_status(struct fetch_screen *out)
{
    pthread_mutex_lock(&g.lock);
    *out = g.screen;
    pthread_mutex_unlock(&g.lock);
}
