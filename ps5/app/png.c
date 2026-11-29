/*
 * A small PNG writer for screenshots: no compression (stored deflate blocks), which every viewer
 * reads and which needs no library.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "png.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t
crc_of(uint8_t const *p, size_t n)
{
    static uint32_t table[256];
    if (!table[1])
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++)
                c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
    uint32_t c = 0xffffffffu;
    while (n--)
        c = table[(c ^ *p++) & 255] ^ (c >> 8);
    return c ^ 0xffffffffu;
}

static void
be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

/* buf holds the type and data, with 4 free bytes before and after for the length and checksum */
static bool
chunk(FILE *f, uint8_t *buf, size_t data)
{
    be32(buf, (uint32_t)data);
    be32(buf + 8 + data, crc_of(buf + 4, 4 + data));
    return fwrite(buf, 1, 12 + data, f) == 12 + data;
}

bool
png_write(char const *path, uint32_t const *rgba, int w, int h, int scale)
{
    int const W = w * scale, H = h * scale;
    size_t const row = 1 + (size_t)W * 3, raw = row * (size_t)H;
    size_t const blocks = (raw + 65534) / 65535, data = 2 + raw + blocks * 5 + 4;
    uint8_t *pixels = malloc(raw), *idat = malloc(data + 12), head[25];
    FILE *f = pixels && idat ? fopen(path, "wb") : NULL;
    if (!f) {
        free(pixels);
        free(idat);
        return false;
    }
    for (int y = 0; y < H; y++) {
        uint8_t *p = pixels + (size_t)y * row;
        *p++ = 0; /* no filter */
        for (int x = 0; x < W; x++) {
            uint32_t c = rgba[(y / scale) * w + x / scale];
            *p++ = (uint8_t)c;
            *p++ = (uint8_t)(c >> 8);
            *p++ = (uint8_t)(c >> 16);
        }
    }
    bool ok = fwrite("\x89PNG\r\n\x1a\n", 1, 8, f) == 8;
    memcpy(head + 4, "IHDR", 4);
    be32(head + 8, (uint32_t)W);
    be32(head + 12, (uint32_t)H);
    memcpy(head + 16, "\x08\x02\x00\x00\x00", 5); /* 8 bits, RGB */
    ok = ok && chunk(f, head, 13);

    memcpy(idat + 4, "IDAT", 4);
    uint8_t *out = idat + 8;
    *out++ = 0x78;
    *out++ = 0x01;
    uint32_t a = 1, b = 0; /* adler-32 */
    for (size_t at = 0; at < raw;) {
        size_t n = raw - at > 65535 ? 65535 : raw - at;
        *out++ = at + n == raw;
        *out++ = (uint8_t)n;
        *out++ = (uint8_t)(n >> 8);
        *out++ = (uint8_t)~n;
        *out++ = (uint8_t)(~n >> 8);
        memcpy(out, pixels + at, n);
        for (size_t i = 0; i < n; i++) {
            a = (a + out[i]) % 65521;
            b = (b + a) % 65521;
        }
        out += n;
        at += n;
    }
    be32(out, (b << 16) | a);
    ok = ok && chunk(f, idat, data);
    uint8_t end[12] = {0, 0, 0, 0, 'I', 'E', 'N', 'D'};
    ok = ok && chunk(f, end, 0);
    ok = !fclose(f) && ok;
    free(pixels);
    free(idat);
    if (!ok)
        remove(path);
    return ok;
}
