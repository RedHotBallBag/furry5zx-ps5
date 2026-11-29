/*
 * What Spectral's core expects to find around it: a few types and helpers from the desktop
 * program, and quiet stand-ins for its windows, dialogs, mouse and sound device.
 *
 * Copyright (C) 2026 RedHotBallBag
 * Helper macros follow src/3rd.h and src/sys_*.h of Spectral (r-lyeh), public domain.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <assert.h>
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/*
 * A save state can go to memory instead of a file (rewind): the one FILE pointer below stands for
 * the buffer, and every other file behaves as usual.
 */
static struct {
    unsigned char *at;
    size_t size, used;
} core_mem;
#define CORE_MEM_FILE ((FILE *)(void *)&core_mem)
static inline size_t
core_fwrite(const void *p, size_t size, size_t n, FILE *f)
{
    if (f != CORE_MEM_FILE)
        return fwrite(p, size, n, f);
    if (size * n > core_mem.size - core_mem.used)
        return 0;
    memcpy(core_mem.at + core_mem.used, p, size * n);
    core_mem.used += size * n;
    return n;
}
static inline size_t
core_fread(void *p, size_t size, size_t n, FILE *f)
{
    if (f != CORE_MEM_FILE)
        return fread(p, size, n, f);
    if (size * n > core_mem.size - core_mem.used)
        return 0;
    memcpy(p, core_mem.at + core_mem.used, size * n);
    core_mem.used += size * n;
    return n;
}
#define fwrite core_fwrite
#define fread core_fread

/* the core prints a lot; it goes nowhere */
static inline int core_quiet(const char *fmt, ...) { (void)fmt; return 0; }
static inline int core_quiet_s(const char *s) { (void)s; return 0; }
#define printf core_quiet
#define puts core_quiet_s

#ifndef DEV
#define DEV 0
#endif
#define TESTS 0
#define REDCODE 0

static char g_core_tmp[256] = ".";
static const char *core_tmp_path(void) { return g_core_tmp; }

/* ------------------------------------------------------- from 3rd.h */

typedef unsigned char byte;
typedef unsigned short word;
typedef unsigned int dword;
typedef unsigned int rgba;

#define countof(x) ((int)(sizeof(x) / sizeof(0 [x])))
#define joint(a, b) a##b
#define join(a, b) joint(a, b)
#define do_once static int join(once, __LINE__) = 1; for (; join(once, __LINE__); join(once, __LINE__) = 0)
#define bswap16 __builtin_bswap16
#define bswap32 __builtin_bswap32
#define bswap64 __builtin_bswap64
#define strcmpi strcasecmp
#ifndef min
#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))
#endif
#define ifdef(sym, t, ...) ifdef_##sym(t, __VA_ARGS__)
#define ifndef(sym, t, ...) ifndef_##sym(t, __VA_ARGS__)
#define ifdef_win32(t, ...) __VA_ARGS__
#define ifndef_win32(t, ...) t
#define ifdef_DEV(t, ...) __VA_ARGS__
#define ifndef_DEV(t, ...) t
#define sys_mkdir(p, m) mkdir(p, m)

#define STB_SPRINTF_IMPLEMENTATION
#include "../spectral/3rd_stb_sprintf.h"
#undef printf
#define printf core_quiet
#define REALLOC realloc
/* the console build also holds zlib (inside the graphics driver), which has its own crc32 */
#define crc32 core_crc32
#include "../spectral/sys_string.h"

static unsigned char *
readfile(const char *pathfile, int *size)
{
    FILE *f = fopen(pathfile, "rb");
    unsigned char *data = NULL;
    long len = 0;
    if (size)
        *size = 0;
    if (!f)
        return NULL;
    if (!fseek(f, 0, SEEK_END) && (len = ftell(f)) >= 0 && len < (16 << 20) && !fseek(f, 0, SEEK_SET)) {
        data = (unsigned char *)calloc(1, (size_t)len + 16);
        if (data && fread(data, 1, (size_t)len, f) != (size_t)len) {
            free(data);
            data = NULL;
        }
    }
    fclose(f);
    if (data && size)
        *size = (int)len;
    return data;
}

static int
writefile(const char *pathfile, const void *blob, int len)
{
    FILE *f = fopen(pathfile, "wb");
    if (!f)
        return 0;
    int ok = fwrite(blob, 1, (size_t)len, f) == (size_t)len;
    fclose(f);
    return ok;
}

/* ------------------------------------------------------- archives */

#define DEFLATE_C
#include "../spectral/3rd_deflate.h"
#include "../spectral/3rd_zlib.h"
#include "../spectral/3rd_gz.h"
#define ZIP_C
#include "../spectral/3rd_zip.h"
#undef printf
#define printf core_quiet

/* RAR archives are not supported */
typedef struct rar rar;
static inline rar *rar_open(const char *f, const char *m) { (void)f; (void)m; return NULL; }
static inline unsigned rar_count(rar *r) { (void)r; return 0; }
static inline char *rar_name(rar *r, unsigned i) { (void)r; (void)i; return ""; }
static inline unsigned rar_size(rar *r, unsigned i) { (void)r; (void)i; return 0; }
static inline unsigned rar_hash(rar *r, unsigned i) { (void)r; (void)i; return 0; }
static inline unsigned rar_codec(rar *r, unsigned i) { (void)r; (void)i; return 0; }
static inline char *rar_modt(rar *r, unsigned i) { (void)r; (void)i; return ""; }
static inline int rar_file(rar *r, unsigned i) { (void)r; (void)i; return 0; }
static inline void *rar_extract(rar *r, unsigned i) { (void)r; (void)i; return NULL; }
static inline void rar_free(rar *r, void *p) { (void)r; (void)p; }
static inline void rar_close(rar *r) { (void)r; }

/* CORE_TMP "/name" in the vendored files becomes a path under the writable folder */
static const char *
core_tmp_join(const char *tail)
{
    return va("%s%s", core_tmp_path(), tail);
}

/* ------------------------------------------------------- the missing desktop */

typedef union TPixel {
    struct { unsigned char r, g, b, a; };
    unsigned rgba;
} TPixel;
typedef struct Tigr {
    int w, h;
    TPixel *pix;
} Tigr;
typedef Tigr window;

static window *app, *canvas, *ui, *overlay, *dialog, *dbg;

static Tigr *
tigrBitmap(int w, int h)
{
    Tigr *t = (Tigr *)calloc(1, sizeof(Tigr));
    t->w = w;
    t->h = h;
    t->pix = (TPixel *)calloc((size_t)w * (size_t)h, sizeof(TPixel));
    return t;
}
static inline TPixel tigrRGBA(int r, int g, int b, int a) { TPixel p; p.r = r; p.g = g; p.b = b; p.a = a; return p; }
static inline TPixel tigrRGB(int r, int g, int b) { return tigrRGBA(r, g, b, 255); }
static inline int tigrMax(int a, int b) { return a > b ? a : b; }
static inline int tigrClamp(int x, int a, int b) { return x < a ? a : x > b ? b : x; }
static inline void tigrBlit(Tigr *d, Tigr *s, int dx, int dy, int sx, int sy, int w, int h) { (void)d; (void)s; (void)dx; (void)dy; (void)sx; (void)sy; (void)w; (void)h; }
static inline void tigrBlitAlpha(Tigr *d, Tigr *s, int dx, int dy, int sx, int sy, int w, int h, float a) { tigrBlit(d, s, dx, dy, sx, sy, w, h); (void)a; }
static inline void tigrSetPostShader(Tigr *t, const char *code, int len) { (void)t; (void)code; (void)len; }

struct mouse { int x, y, lb, mb, rb, wheel, cursor; };
static inline struct mouse mouse(void) { struct mouse m = {0}; return m; }
static inline int *mouse_offsets(void) { static int o[2]; return o; }
static inline void mouse_clip(int on) { (void)on; }
static inline void mouse_cursor(int shape) { (void)shape; }

static inline void alert(const char *text) { (void)text; }
static inline void die(const char *text) { (void)text; abort(); }
static inline const char *prompt(const char *a, const char *b, const char *def) { (void)a; (void)b; return def; }
static inline void ui_dialog_new(const char *title) { (void)title; }
static inline void ui_dialog_separator(void) {}
static inline void ui_dialog_option(int enabled, const char *text, void *cb, unsigned key, const char *arg) { (void)enabled; (void)text; (void)cb; (void)key; (void)arg; }
static inline void ui_notify(const char *text) { (void)text; }

static inline int key_down(int k) { (void)k; return 0; }
static inline int key_pressed(int k) { (void)k; return 0; }
static inline int key_repeat(int k) { (void)k; return 0; }

enum { TK_ESCAPE = 27, TK_SPACE = 32, TK_RETURN = 13, TK_TAB = 9, TK_LEFT = 300, TK_RIGHT, TK_UP, TK_DOWN, TK_SHIFT, TK_CONTROL };
#define FIRE_STR ""

#define SPECTRAL "v1.18-WIP"
/* the core's picture: 384 x 303 around the 256 x 192 paper (from src/app.c) */
enum { _256 = 384, _255 = _256 - 1, _257 = _256 + 1, _32 = (_256 - 256) / 2 };
enum { _192 = 304 - 1, _191 = _192 - 1, _193 = _192 + 1, _24 = (_192 - 192) / 2 };
#define _320 (app->w)
#define _240 (app->h)
void sys_audio(void);

#include "../spectral/sys_video.h"

/* drive sounds */
static inline int play(int sample, unsigned count) { (void)sample; (void)count; return 0; }
static inline void mixer_reset(void) {}

/* ------------------------------------------------------- sound */

#define AUDIO_FREQUENCY 44100
#define AUDIO_CHANNELS 2
#define CORE_AUDIO_MAX 8192
static float g_audio[CORE_AUDIO_MAX * 2];
static size_t g_audio_count;

static void audio_reset(void) { g_audio_count = 0; }

/* the core calls this once per output sample; same stereo mix as Spectral's sys_audio.h */
static void
audio_queue(float sample, float samples[7], int ays)
{
    extern int ZX_STEREO;
    float l = sample, r = sample;
    if (ZX_STEREO) {
        float buzz = samples[0];
        float a = (samples[1] + samples[4]) / ays;
        float b = (samples[2] + samples[5]) / ays;
        float c = (samples[3] + samples[6]) / ays;
        float al = ZX_STEREO > 1 ? a + c * 0.50f : a + b * 0.50f;
        float ar = ZX_STEREO > 1 ? b + c * 0.50f : c + b * 0.50f;
        float master = 0.98f * !!sample;
        l = (buzz * 0.50f + al / 1.5f * 0.50f) * master;
        r = (buzz * 0.50f + ar / 1.5f * 0.50f) * master;
    }
    if (g_audio_count < CORE_AUDIO_MAX) {
        g_audio[g_audio_count * 2] = l;
        g_audio[g_audio_count * 2 + 1] = r;
        g_audio_count++;
    }
}
