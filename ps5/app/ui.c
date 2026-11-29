/*
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ui.h"

#include <stdio.h>
#include <string.h>

void
ui_stripes(struct vkr *r, float x, float y, float w, float h)
{
    static uint32_t const colour[4] = {VKR_RGB(214, 40, 48), VKR_RGB(250, 205, 40), VKR_RGB(40, 180, 80), VKR_RGB(30, 160, 220)};
    for (int i = 0; i < 4; i++) {
        float x0 = x + (float)i * w;
        float xy[8] = {x0, y + h, x0 + w, y + h, x0 + w + h * 0.6f, y, x0 + h * 0.6f, y};
        vkr_poly(r, xy, 4, colour[i]);
    }
}

void
ui_text_right(struct vkr *r, enum vkr_font f, float size, float x, float y, uint32_t color, char const *s)
{
    vkr_text(r, f, size, x - vkr_text_width(r, f, size, s), y, color, s);
}

void
ui_text_centre(struct vkr *r, enum vkr_font f, float size, float x, float y, uint32_t color, char const *s)
{
    vkr_text(r, f, size, x - vkr_text_width(r, f, size, s) * 0.5f, y, color, s);
}

/* Not past the middle of a UTF-8 character. */
static size_t
back_one(char const *s, size_t n)
{
    if (n)
        n--;
    while (n && ((unsigned char)s[n] & 0xc0) == 0x80)
        n--;
    return n;
}

void
ui_fit(struct vkr *r, enum vkr_font f, float size, float width, char const *s, char *out, size_t cap)
{
    snprintf(out, cap, "%s", s);
    if (vkr_text_width(r, f, size, out) <= width)
        return;
    size_t n = strlen(out);
    while (n > 1) {
        n = back_one(s, n);
        if (n + 4 > cap)
            continue;
        memcpy(out, s, n);
        memcpy(out + n, "...", 4);
        if (vkr_text_width(r, f, size, out) <= width)
            return;
    }
}

float
ui_wrap(struct vkr *r, enum vkr_font f, float size, float x, float y, float width, int lines, uint32_t color,
        char const *s)
{
    char line[300];
    while (*s && lines > 0) {
        while (*s == ' ')
            s++;
        size_t fits = 0, i = 0;
        for (;; i++) {
            if (s[i] != ' ' && s[i])
                continue;
            size_t n = i < sizeof(line) - 1 ? i : sizeof(line) - 1;
            memcpy(line, s, n);
            line[n] = 0;
            if (vkr_text_width(r, f, size, line) > width)
                break;
            fits = n;
            if (!s[i])
                break;
        }
        if (lines == 1 || !fits) {
            ui_fit(r, f, size, width, s, line, sizeof(line));
            s += lines == 1 ? strlen(s) : i;
        } else {
            memcpy(line, s, fits);
            line[fits] = 0;
            s += fits;
        }
        vkr_text(r, f, size, x, y, color, line);
        y += size * 1.3f;
        lines--;
    }
    return y;
}

void
ui_star(struct vkr *r, float cx, float cy, float radius, uint32_t color)
{
    /* five points: unit circle at -90, -54, -18 ... degrees */
    static float const dir[10][2] = {{0.0f, -1.0f},      {0.588f, -0.809f}, {0.951f, -0.309f}, {0.951f, 0.309f},
                                     {0.588f, 0.809f},   {0.0f, 1.0f},      {-0.588f, 0.809f}, {-0.951f, 0.309f},
                                     {-0.951f, -0.309f}, {-0.588f, -0.809f}};
    for (int i = 0; i < 10; i += 2) {
        int left = (i + 9) % 10, right = (i + 1) % 10;
        float in = radius * 0.46f;
        float tip[2] = {cx + dir[i][0] * radius, cy + dir[i][1] * radius};
        float a[2] = {cx + dir[left][0] * in, cy + dir[left][1] * in};
        float b[2] = {cx + dir[right][0] * in, cy + dir[right][1] * in};
        vkr_tri(r, tip[0], tip[1], a[0], a[1], cx, cy, color);
        vkr_tri(r, tip[0], tip[1], cx, cy, b[0], b[1], color);
    }
}
