/*
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "import.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define MOST_FILES 1200                 /* as many as the shelf holds */
#define MOST_DEPTH 6                    /* folders inside folders */
#define BIGGEST (24 * 1024 * 1024)      /* no Spectrum file comes near this */
#define PATH_MAX_HERE 700

static struct {
    pthread_mutex_t lock;
    pthread_t thread;
    bool threaded, ran;
    void (*log)(char const *fmt, ...);
    char usb_root[300], games[320];
    struct import_status status; /* lock held */
    bool cancel;                 /* lock held */
    char (*list)[PATH_MAX_HERE]; /* the worker's own */
    int count;
} g = {.lock = PTHREAD_MUTEX_INITIALIZER};

static bool
cancelled(void)
{
    pthread_mutex_lock(&g.lock);
    bool c = g.cancel;
    pthread_mutex_unlock(&g.lock);
    return c;
}

/* Whether the name ends in the extension, whatever its case. */
static bool
ends(char const *name, size_t len, char const *ext)
{
    size_t n = strlen(ext);
    if (len <= n)
        return false;
    for (size_t i = 0; i < n; i++)
        if (tolower((unsigned char)name[len - n + i]) != ext[i])
            return false;
    return true;
}

/* A file that is a Spectrum program by its name alone. (.rom and .scr belong to too many machines.) */
static bool
spectrum_name(char const *name, size_t len)
{
    static char const *const ext[] = {".tap", ".tzx", ".pzx", ".csw", ".z80", ".sna", ".szx", ".dsk"};
    for (size_t i = 0; i < sizeof(ext) / sizeof(ext[0]); i++)
        if (ends(name, len, ext[i]))
            return true;
    return false;
}

static unsigned
le16(uint8_t const *p)
{
    return p[0] | (unsigned)p[1] << 8;
}

static uint32_t
le32(uint8_t const *p)
{
    return le16(p) | (uint32_t)le16(p + 2) << 16;
}

/* A zip counts only when its list of contents names a Spectrum file: sticks carry other zips too. */
static bool
zip_holds_a_game(char const *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return false;
    bool found = false;
    uint8_t *tail = NULL, *list = NULL;
    long size;
    if (fseek(f, 0, SEEK_END) || (size = ftell(f)) < 22)
        goto out;
    size_t t = size < 65557 ? (size_t)size : 65557;
    tail = malloc(t);
    if (!tail || fseek(f, size - (long)t, SEEK_SET) || fread(tail, 1, t, f) != t)
        goto out;
    size_t end = t - 22;
    while (le32(tail + end) != 0x06054b50u && end)
        end--;
    if (le32(tail + end) != 0x06054b50u)
        goto out;
    uint32_t bytes = le32(tail + end + 12), at = le32(tail + end + 16);
    if (!bytes || bytes > (1u << 20) || at > (uint32_t)size)
        goto out;
    list = malloc(bytes);
    if (!list || fseek(f, (long)at, SEEK_SET) || fread(list, 1, bytes, f) != bytes)
        goto out;
    for (size_t p = 0; !found && p + 46 <= bytes && le32(list + p) == 0x02014b50u;) {
        size_t name = le16(list + p + 28), skip = (size_t)46 + name + le16(list + p + 30) + le16(list + p + 32);
        if (p + 46 + name > bytes)
            break;
        found = spectrum_name((char const *)list + p + 46, name);
        p += skip;
    }
out:
    free(tail);
    free(list);
    fclose(f);
    return found;
}

static bool
wanted(char const *path, char const *name)
{
    size_t len = strlen(name);
    if (spectrum_name(name, len))
        return true;
    if (ends(name, len, ".gz"))
        return spectrum_name(name, len - 3);
    return ends(name, len, ".zip") && zip_holds_a_game(path);
}

static void
look_in(char const *dir, int depth)
{
    DIR *d = opendir(dir);
    if (!d)
        return;
    struct dirent *e;
    while (g.count < MOST_FILES && !cancelled() && (e = readdir(d))) {
        char path[PATH_MAX_HERE];
        struct stat st;
        if (e->d_name[0] == '.' || (size_t)snprintf(path, sizeof(path), "%s/%s", dir, e->d_name) >= sizeof(path) ||
            stat(path, &st))
            continue;
        if (S_ISDIR(st.st_mode)) {
            if (depth < MOST_DEPTH)
                look_in(path, depth + 1);
        } else if (S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size <= BIGGEST && wanted(path, e->d_name)) {
            memcpy(g.list[g.count++], path, sizeof(path));
            pthread_mutex_lock(&g.lock);
            g.status.found = g.count;
            pthread_mutex_unlock(&g.lock);
        }
    }
    closedir(d);
}

static bool
same_contents(char const *a, char const *b)
{
    FILE *x = fopen(a, "rb"), *y = fopen(b, "rb");
    bool same = x && y;
    while (same) {
        char p[4096], q[4096];
        size_t n = fread(p, 1, sizeof(p), x), m = fread(q, 1, sizeof(q), y);
        same = n == m && !memcmp(p, q, n);
        if (!n)
            break;
    }
    if (x)
        fclose(x);
    if (y)
        fclose(y);
    return same;
}

/* Written beside the target and renamed, so a half-copied game never reaches the shelf. */
static bool
copy(char const *from, char const *to)
{
    char part[PATH_MAX_HERE + 16];
    snprintf(part, sizeof(part), "%s.part", to);
    FILE *in = fopen(from, "rb"), *out = in ? fopen(part, "wb") : NULL;
    bool ok = in && out;
    while (ok) {
        char block[32768];
        size_t n = fread(block, 1, sizeof(block), in);
        if (!n) {
            ok = !ferror(in);
            break;
        }
        ok = fwrite(block, 1, n, out) == n && !cancelled();
    }
    if (in)
        fclose(in);
    if (out)
        ok = !fclose(out) && ok;
    ok = ok && !rename(part, to);
    if (!ok)
        remove(part);
    return ok;
}

/* Into the games folder under its own name; another game of that name gets a number. */
static void
bring(char const *from)
{
    char const *name = strrchr(from, '/');
    name = name ? name + 1 : from;
    /* the number goes before the first extension: "Jet Pac (2).tap.zip" */
    size_t stem = strlen(name);
    for (int pass = 0; pass < 2; pass++) {
        size_t i = stem;
        while (i > 1 && name[i - 1] != '.')
            i--;
        if (i > 1 && stem - i < 4)
            stem = i - 1;
    }
    int result = 0; /* 1 copied, 2 there already */
    for (int n = 1; n < 100 && !result; n++) {
        char to[PATH_MAX_HERE];
        struct stat st;
        if (n == 1)
            snprintf(to, sizeof(to), "%s/%.200s", g.games, name);
        else
            snprintf(to, sizeof(to), "%s/%.*s (%d)%s", g.games, (int)(stem < 190 ? stem : 190), name, n, name + stem);
        if (stat(to, &st)) {
            if (!copy(from, to))
                break;
            result = 1;
        } else if (same_contents(from, to)) {
            result = 2;
        }
    }
    if (!result && !cancelled())
        g.log("import: could not copy %s (error %d)", from, errno);
    pthread_mutex_lock(&g.lock);
    if (result == 1)
        g.status.copied++;
    else if (result == 2)
        g.status.had++;
    else if (!g.cancel)
        g.status.failed++;
    pthread_mutex_unlock(&g.lock);
}

static void
work(void)
{
    g.ran = true;
    g.count = 0;
    g.list = malloc((size_t)MOST_FILES * PATH_MAX_HERE);
    for (int i = 0; g.list && i < USB_PORTS && !cancelled(); i++) {
        char root[320];
        snprintf(root, sizeof(root), "%s%d", g.usb_root, i);
        DIR *d = opendir(root);
        if (!d) {
            g.log("import: %s cannot be read (error %d)", root, errno);
            continue;
        }
        closedir(d);
        int before = g.count;
        look_in(root, 0);
        g.log("import: %s holds %d games", root, g.count - before);
        pthread_mutex_lock(&g.lock);
        g.status.drives++;
        pthread_mutex_unlock(&g.lock);
    }
    for (int i = 0; i < g.count && !cancelled(); i++)
        bring(g.list[i]);
    free(g.list);
    g.list = NULL;
    pthread_mutex_lock(&g.lock);
    g.status.stopped = g.cancel;
    g.status.done = true;
    g.log("import: found %d, copied %d, had %d, failed %d", g.status.found, g.status.copied, g.status.had,
          g.status.failed);
    pthread_mutex_unlock(&g.lock);
}

static void *
thread(void *arg)
{
    (void)arg;
    work();
    return NULL;
}

void
import_start(char const *usb_root, char const *games_dir, void (*log)(char const *fmt, ...), bool threaded)
{
    if (g.status.running)
        return;
    snprintf(g.usb_root, sizeof(g.usb_root), "%s", usb_root);
    snprintf(g.games, sizeof(g.games), "%s", games_dir);
    g.log = log;
    g.ran = false;
    g.cancel = false;
    g.status = (struct import_status){.running = true};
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
import_tick(void)
{
    if (g.status.running && !g.threaded && !g.ran)
        work();
}

void
import_status(struct import_status *out)
{
    pthread_mutex_lock(&g.lock);
    *out = g.status;
    pthread_mutex_unlock(&g.lock);
}

void
import_cancel(void)
{
    pthread_mutex_lock(&g.lock);
    g.cancel = true;
    pthread_mutex_unlock(&g.lock);
}

void
import_end(void)
{
    if (g.threaded)
        pthread_join(g.thread, NULL);
    g.threaded = false;
    pthread_mutex_lock(&g.lock);
    g.status = (struct import_status){0};
    pthread_mutex_unlock(&g.lock);
}
