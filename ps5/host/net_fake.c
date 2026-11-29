/*
 * Stands in for the network in the app test: answers from memory, never touches the real site.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../net/net.h"
#include "../app/png.h"

int fake_net_requests;
int fake_net_fail;              /* non-zero: every request fails */
char fake_net_last[1200];
char const *fake_net_game_file; /* what any game download returns */

void net_start(void (*log)(char const *fmt, ...)) { (void)log; }
void net_abort(void) {}
bool net_add_test_root(char const *pem) { (void)pem; return true; }

/* a made-up loading screen: bands of colour with a frame */
static void
screen(uint8_t *s)
{
    memset(s, 0, 6912);
    for (int y = 0; y < 192; y++) {
        int line = ((y & 0xc0) << 5) | ((y & 7) << 8) | ((y & 0x38) << 2);
        for (int c = 0; c < 32; c++)
            s[line + c] = (y < 8 || y >= 184 || c == 0 || c == 31) ? 0xff : ((y / 4 + c) & 1) ? 0x0f : 0x00;
    }
    for (int row = 0; row < 24; row++)
        for (int c = 0; c < 32; c++)
            s[6144 + row * 32 + c] = (uint8_t)(0x40 | (1 + (row / 4) % 6) | ((c / 8) << 3));
}

int
net_get(char const *url, size_t max, uint8_t **data, size_t *len, volatile size_t *received, char *error,
        size_t error_cap)
{
    fake_net_requests++;
    snprintf(fake_net_last, sizeof(fake_net_last), "%s", url);
    *data = NULL;
    *len = 0;
    if (fake_net_fail) {
        snprintf(error, error_cap, "cannot find spectrumcomputing.co.uk (is the console online?)");
        return -1;
    }
    char const *text = NULL;
    if (strstr(url, ".txt"))
        text = "MANIC MINER\r\n\r\nThis stands in for the instructions of a real game. Miner Willy, while prospecting "
               "down Surbiton way, stumbles upon an ancient, long forgotten mine-shaft and on further exploration "
               "finds this one very long line which has to be wrapped to fit the panel.\r\n\r\n"
               "1\r\n2\r\n3\r\n4\r\n5\r\n6\r\n7\r\n8\r\n9\r\n10\r\n11\r\n12\r\n13\r\n14\r\n15\r\n"
               "16\r\n17\r\n18\r\n19\r\n20\r\n21\r\n22\r\n23\r\n24\r\n25\r\n26\r\n27\r\n28\r\nThe end.\r\n";
    else if (strstr(url, ".pok"))
        text = "NInfinite lives\r\nM  8 40000  77   0\r\nZ  8 40001  78   0\r\nNChoose lives\r\nZ  8 40002 256   0\r\n"
               "NNo nasties\r\nZ  8 40003  79   0\r\nY\r\n";
    if (text) {
        *len = strlen(text);
        *data = malloc(*len);
        memcpy(*data, text, *len);
    } else if (strstr(url, ".jpg") && !strstr(url, "maps")) {
        /* a cover: an inlay scanned with its flaps, wider than tall, with a sun over hills */
        static uint32_t art[330 * 220];
        unsigned seed = 0;
        for (char const *c = url; *c; c++)
            seed = seed * 31 + (unsigned char)*c;
        for (int y = 0; y < 220; y++)
            for (int x = 0; x < 330; x++) {
                int dx = x - 165, dy = y - 105;
                uint32_t colour = y < 40 ? 0xff202020u : y > 160 + (x % 70) / 3 ? 0xff208040u : 0xff000000u | ((seed & 0x7f7f7f) + 0x303030);
                if (dx * dx + dy * dy < 2600)
                    colour = 0xff30d8ffu;
                art[y * 330 + x] = colour;
            }
        *data = malloc(max);
        FILE *f = png_write("/tmp/furry5zx-cover.png", art, 330, 220, 2) ? fopen("/tmp/furry5zx-cover.png", "rb") : NULL;
        if (f) {
            *len = fread(*data, 1, max, f);
            fclose(f);
        }
    } else if (strstr(url, ".png") || strstr(url, ".jpg") || strstr(url, ".gif")) {
        /* a map: a checked floor with a few rooms */
        static uint32_t map[600 * 400];
        for (int y = 0; y < 400; y++)
            for (int x = 0; x < 600; x++)
                map[y * 600 + x] = (x % 120 < 4 || y % 100 < 4) ? 0xff30d0f0u : ((x / 10 + y / 10) & 1) ? 0xff603010u : 0xff302018u;
        *data = malloc(max);
        FILE *f = png_write("/tmp/furry5zx-map.png", map, 600, 400, 2) ? fopen("/tmp/furry5zx-map.png", "rb") : NULL;
        if (f) {
            *len = fread(*data, 1, max, f);
            fclose(f);
        }
    } else if (strstr(url, ".scr")) {
        *data = malloc(6912);
        screen(*data);
        *len = 6912;
    } else {
        FILE *f = fake_net_game_file ? fopen(fake_net_game_file, "rb") : NULL;
        if (!f) {
            snprintf(error, error_cap, "the server answered 404");
            return 404;
        }
        *data = malloc(max);
        *len = fread(*data, 1, max, f);
        fclose(f);
    }
    if (received)
        *received = *len;
    error[0] = 0;
    return 200;
}
