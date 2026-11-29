/*
 * Colours and small drawing helpers.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stddef.h>
#include "../gfx/vkr.h"

#define WHITE VKR_RGB(240, 242, 248)
#define DIM VKR_RGB(160, 166, 182)
#define FAINT VKR_RGB(104, 110, 128)
#define PANEL VKR_RGBA(18, 19, 28, 236)
#define PANEL_SOLID VKR_RGB(18, 19, 28)
#define ACCENT VKR_RGB(250, 205, 40)
#define INK_DARK VKR_RGB(20, 20, 26)
#define GOOD VKR_RGB(90, 220, 130)
#define BAD VKR_RGB(240, 100, 100)

/* The Spectrum's four slanted stripes. */
void ui_stripes(struct vkr *r, float x, float y, float w, float h);
void ui_text_right(struct vkr *r, enum vkr_font f, float size, float x, float y, uint32_t color, char const *s);
void ui_text_centre(struct vkr *r, enum vkr_font f, float size, float x, float y, uint32_t color, char const *s);
/* Cuts a long text to fit, with "...". */
void ui_fit(struct vkr *r, enum vkr_font f, float size, float width, char const *s, char *out, size_t cap);
/* Draws over at most `lines` lines, breaking at spaces; returns the y below the last one. */
float ui_wrap(struct vkr *r, enum vkr_font f, float size, float x, float y, float width, int lines, uint32_t color,
              char const *s);
void ui_star(struct vkr *r, float cx, float cy, float radius, uint32_t color);
