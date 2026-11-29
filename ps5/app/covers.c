/*
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "covers.h"
#include "image.h"
#include "../net/fetch.h"
#include "../net/net.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define WANTED 16
#define KNOWN 96

enum { FREE, READY, TAKEN, FAILED };

static struct {
    pthread_mutex_t lock;
    pthread_t thread;
    bool threaded;
    atomic_bool quit;
    void (*log)(char const *fmt, ...);
    struct cover_want want[WANTED];
    int wanted;
    struct {
        uint32_t id;
        int state;
        uint32_t *pixels;
    } known[KNOWN];
    int next; /* where the oldest is overwritten */
} g = {.lock = PTHREAD_MUTEX_INITIALIZER};

/* Each output pixel is the average of the input pixels it covers. */
void
covers_fit(uint32_t const *in, int w, int h, uint32_t *out)
{
    float shape = (float)w / (float)h, want = (float)COVER_W / (float)COVER_H;
    /* close to a cassette's shape: fill and trim; otherwise show it whole on black */
    bool fill = shape > want * 0.82f && shape < want * 1.25f;
    float sx = (float)COVER_W / (float)w, sy = (float)COVER_H / (float)h;
    float scale = fill ? (sx > sy ? sx : sy) : (sx < sy ? sx : sy);
    float ox = ((float)COVER_W - (float)w * scale) * 0.5f, oy = ((float)COVER_H - (float)h * scale) * 0.5f;
    for (int y = 0; y < COVER_H; y++)
        for (int x = 0; x < COVER_W; x++) {
            float fx0 = ((float)x - ox) / scale, fx1 = ((float)x + 1 - ox) / scale;
            float fy0 = ((float)y - oy) / scale, fy1 = ((float)y + 1 - oy) / scale;
            int x0 = (int)fx0, x1 = (int)fx1, y0 = (int)fy0, y1 = (int)fy1;
            if (fx1 <= 0 || fy1 <= 0 || fx0 >= (float)w || fy0 >= (float)h) {
                out[y * COVER_W + x] = 0xff0c0a0au;
                continue;
            }
            if (x0 < 0) x0 = 0;
            if (y0 < 0) y0 = 0;
            if (x1 <= x0) x1 = x0 + 1;
            if (y1 <= y0) y1 = y0 + 1;
            if (x1 > w) x1 = w;
            if (y1 > h) y1 = h;
            unsigned sum[3] = {0, 0, 0}, n = 0;
            int step_x = (x1 - x0) / 6 + 1, step_y = (y1 - y0) / 6 + 1;
            for (int j = y0; j < y1; j += step_y)
                for (int i = x0; i < x1; i += step_x) {
                    uint32_t c = in[(size_t)j * (size_t)w + (size_t)i];
                    sum[0] += c & 255;
                    sum[1] += (c >> 8) & 255;
                    sum[2] += (c >> 16) & 255;
                    n++;
                }
            if (!n)
                n = 1;
            out[y * COVER_W + x] = 0xff000000u | (sum[2] / n) << 16 | (sum[1] / n) << 8 | (sum[0] / n);
        }
}

static uint32_t *
make(struct cover_want const *w)
{
    struct stat st;
    uint8_t *data = NULL;
    size_t len = 0;
    if (!stat(w->file, &st) && st.st_size > 0 && st.st_size < (8 << 20)) {
        FILE *f = fopen(w->file, "rb");
        if (f) {
            data = malloc((size_t)st.st_size);
            len = data ? fread(data, 1, (size_t)st.st_size, f) : 0;
            fclose(f);
        }
    } else {
        char url[1200], error[160];
        fetch_url(w->server, url, sizeof(url));
        int status = net_get(url, 8u << 20, &data, &len, NULL, error, sizeof(error));
        if (status != 200) {
            g.log("cover %u: %s", w->id, error);
            return NULL;
        }
        FILE *f = fopen(w->file, "wb");
        if (f) {
            if (fwrite(data, 1, len, f) != len) {
                fclose(f);
                remove(w->file);
            } else {
                fclose(f);
            }
        }
    }
    int width, height;
    uint32_t *picture = data && len ? image_decode(data, len, &width, &height) : NULL;
    free(data);
    if (!picture) {
        g.log("cover %u: not a picture", w->id);
        return NULL;
    }
    uint32_t *out = malloc(COVER_W * COVER_H * 4);
    if (out)
        covers_fit(picture, width, height, out);
    free(picture);
    return out;
}

static int
find(uint32_t id)
{
    for (int i = 0; i < KNOWN; i++)
        if (g.known[i].state != FREE && g.known[i].id == id)
            return i;
    return -1;
}

void
covers_tick(void)
{
    struct cover_want w;
    bool have = false;
    pthread_mutex_lock(&g.lock);
    for (int i = 0; i < g.wanted && !have; i++)
        if (find(g.want[i].id) < 0) {
            w = g.want[i];
            have = true;
        }
    pthread_mutex_unlock(&g.lock);
    if (!have)
        return;
    uint32_t *pixels = make(&w);
    pthread_mutex_lock(&g.lock);
    int at = g.next;
    g.next = (g.next + 1) % KNOWN;
    free(g.known[at].pixels);
    g.known[at].id = w.id;
    g.known[at].state = pixels ? READY : FAILED;
    g.known[at].pixels = pixels;
    pthread_mutex_unlock(&g.lock);
}

static void *
thread(void *arg)
{
    (void)arg;
    while (!atomic_load(&g.quit)) {
        covers_tick();
        usleep(15 * 1000);
    }
    return NULL;
}

void
covers_start(void (*log)(char const *fmt, ...), bool threaded)
{
    g.log = log;
    atomic_store(&g.quit, false);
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
covers_stop(void)
{
    atomic_store(&g.quit, true);
    if (g.threaded) {
        net_abort();
        pthread_join(g.thread, NULL);
    }
    g.threaded = false;
}

void
covers_want(struct cover_want const *want, int count)
{
    pthread_mutex_lock(&g.lock);
    g.wanted = count < WANTED ? count : WANTED;
    memcpy(g.want, want, (size_t)g.wanted * sizeof(*want));
    pthread_mutex_unlock(&g.lock);
}

bool
covers_take(uint32_t *id, uint32_t **pixels)
{
    bool found = false;
    pthread_mutex_lock(&g.lock);
    for (int i = 0; i < KNOWN && !found; i++)
        if (g.known[i].state == READY) {
            *id = g.known[i].id;
            *pixels = g.known[i].pixels;
            g.known[i].pixels = NULL;
            g.known[i].state = TAKEN;
            found = true;
        }
    pthread_mutex_unlock(&g.lock);
    return found;
}

void
covers_forget(uint32_t id)
{
    pthread_mutex_lock(&g.lock);
    int i = find(id);
    if (i >= 0 && g.known[i].state == TAKEN)
        g.known[i].state = FREE;
    pthread_mutex_unlock(&g.lock);
}
