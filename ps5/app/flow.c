/*
 * My Games as a shelf of cassettes: a cover flow, each tape wearing the game's own cover when the
 * database holds one, and a drawn one when it does not.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "app_int.h"
#include "image.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define SHOWN 4          /* tapes each side of the middle one */
/* the middle case, standing on the shelf */
#define CARD_H 480.0f
#define CARD_W (CARD_H * (float)COVER_W / (float)COVER_H)
#define MIDDLE_Y 455.0f
#define FLOOR_Y 715.0f

static int
wrap(int v, int count)
{
    return count ? ((v % count) + count) % count : 0;
}

void
flow_input(struct app *a, struct nav const *n)
{
    int count = a->mine_count, step = 0;
    if (!count)
        return;
    if (n->left || n->up) step = -1;
    if (n->right || n->down) step = 1;
    if (n->page_up) step = -5;
    if (n->page_down) step = 5;
    if (step)
        a->mine_row = wrap(a->mine_row + step, count);
    /* a typed letter jumps to the next title that starts with it */
    for (int i = 0; i < n->typed_count; i++) {
        char c = n->typed[i] | 32;
        for (int k = 1; k <= count; k++) {
            int at = wrap(a->mine_row + k, count);
            if ((a->mine[at].title[0] | 32) == c) {
                a->mine_row = at;
                break;
            }
        }
    }
}

/* ------------------------------------------------------------- the art */

static int
art_image(struct app *a, struct vkr *r, char const *name)
{
    char path[400];
    static uint32_t fitted[COVER_W * COVER_H];
    snprintf(path, sizeof(path), "%s/covers/%s.png", a->env.asset_dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) {
        a->env.log("art missing: %s", path);
        return -1;
    }
    static uint8_t data[1 << 20];
    size_t len = fread(data, 1, sizeof(data), f);
    fclose(f);
    int w, h;
    uint32_t *picture = image_decode(data, len, &w, &h);
    if (!picture)
        return -1;
    covers_fit(picture, w, h, fitted);
    free(picture);
    return vkr_image_create(r, COVER_W, COVER_H, fitted);
}

static void
load_art(struct app *a, struct vkr *r)
{
    char name[16];
    a->art_loaded = true;
    for (int i = 0; i < DUMMY_COVERS; i++) {
        snprintf(name, sizeof(name), "tape%d", i + 1);
        a->dummy_image[i] = art_image(a, r, name);
    }
    a->welcome_image = art_image(a, r, "welcome");
    a->basic_image = art_image(a, r, "basic");
    for (int i = 0; i < COVER_TEXTURES; i++)
        a->cover[i].image = -1;
}

static uint32_t
title_of(struct mine const *m)
{
    return m->id ? m->id : m->match;
}

/* The cover held for a title, or -1. */
static int
cover_of(struct app *a, uint32_t id)
{
    for (int i = 0; id && i < COVER_TEXTURES; i++)
        if (a->cover[i].image >= 0 && a->cover[i].id == id) {
            a->cover[i].used = a->now;
            return a->cover[i].image;
        }
    return -1;
}

/* Takes finished covers, making room by dropping the one longest out of sight. */
static void
take_covers(struct app *a, struct vkr *r)
{
    uint32_t id, *pixels;
    for (int n = 0; n < 2 && covers_take(&id, &pixels); n++) {
        int at = 0;
        for (int i = 0; i < COVER_TEXTURES; i++) {
            if (a->cover[i].image < 0) {
                at = i;
                break;
            }
            if (a->cover[i].used < a->cover[at].used)
                at = i;
        }
        if (a->cover[at].image >= 0) {
            covers_forget(a->cover[at].id);
            vkr_image_update(r, a->cover[at].image, pixels);
        } else {
            a->cover[at].image = vkr_image_create(r, COVER_W, COVER_H, pixels);
        }
        a->cover[at].id = id;
        a->cover[at].used = a->now;
        free(pixels);
    }
}

/* Asks for the covers around the middle, nearest first. */
static void
want_covers(struct app *a)
{
    static struct cover_want want[2 * SHOWN + 1];
    int n = 0;
    for (int d = 0; d <= SHOWN && d * 2 < a->mine_count + 1; d++)
        for (int side = 0; side < (d ? 2 : 1); side++) {
            struct mine const *m = &a->mine[wrap(a->mine_row + (side ? -d : d), a->mine_count)];
            uint32_t id = title_of(m);
            int index = a->db && id ? db_find(a->db, id) : -1;
            if (index < 0 || cover_of(a, id) >= 0 || n >= 2 * SHOWN + 1)
                continue;
            static struct db_extra extra[MAX_EXTRAS];
            int count = db_extras(a->db, index, extra, MAX_EXTRAS);
            for (int i = 0; i < count; i++) {
                if (extra[i].kind != DB_EX_COVER)
                    continue;
                char dir[400];
                snprintf(dir, sizeof(dir), "%s/art/%u", a->env.data_dir, id);
                mkdir(dir, 0777);
                want[n].id = id;
                snprintf(want[n].server, sizeof(want[n].server), "%s", extra[i].path);
                char const *base = strrchr(extra[i].path, '/');
                snprintf(want[n].file, sizeof(want[n].file), "%s/%.200s", dir, base ? base + 1 : "cover");
                n++;
                break;
            }
        }
    covers_want(want, n);
}

/* ------------------------------------------------------------- drawing */

static uint32_t
shade(int level, int alpha)
{
    return VKR_RGBA(level, level, level, alpha);
}

/* One cassette in its case, `at` places from the middle. */
static void
draw_tape(struct app *a, struct vkr *r, int index, float at)
{
    struct mine const *m = &a->mine[index];
    float side = at < 0 ? -1.0f : 1.0f, d = at * side, near = d < 1.0f ? d : 1.0f;
    float cx = VKR_W * 0.5f + side * (d < 1.0f ? d * 500.0f : 500.0f + (d - 1.0f) * 150.0f);
    float scale = 1.0f - 0.20f * near - (d > 1.0f ? 0.025f * (d - 1.0f) : 0.0f);
    int own = cover_of(a, title_of(m));
    int image = m->kind == MINE_WELCOME ? a->welcome_image : m->kind == MINE_BASIC ? a->basic_image : own;
    float h = CARD_H * scale, w = CARD_W * scale * (1.0f - 0.40f * near);
    /* tapes at the sides turn to face the middle: the edge near the middle is further away */
    float left = 1.0f + (at > 0 ? 0.34f * near : 0.0f), right = 1.0f + (at < 0 ? 0.34f * near : 0.0f);
    float cy = FLOOR_Y - h * 0.5f - 14.0f * near;
    int level = (int)(255.0f - 120.0f * near - (d > 1.0f ? 14.0f * (d - 1.0f) : 0.0f));
    bool drawn = image < 0;
    if (drawn)
        image = a->dummy_image[(unsigned)(m->title[0] + m->title[1]) % DUMMY_COVERS];

    /* the clear case: a dark frame, a lighter spine down the left */
    float const b = 11.0f * scale, spine = 20.0f * scale * (1.0f - 0.5f * near);
    vkr_image_turned(r, -1, cx - w * 0.5f - b - spine, cy, w + 2 * b + spine, h + 2 * b * left, left, right, 0, 1,
                     VKR_RGB(level / 5, level / 5, level / 4), VKR_RGB(level / 12, level / 12, level / 9));
    vkr_image_turned(r, -1, cx - w * 0.5f - spine - 2.0f, cy, spine * 0.45f, (h - 6.0f) , left, left, 0, 1,
                     VKR_RGBA(level, level, level, 60), VKR_RGBA(level, level, level, 14));
    vkr_image_turned(r, image, cx - w * 0.5f, cy, w, h, left, right, 0.0f, 1.0f, shade(level, 255), shade(level, 255));
    /* a gleam across the top of the plastic */
    vkr_image_turned(r, -1, cx - w * 0.5f, cy, w, h, left, right, 0, 1, VKR_RGBA(255, 255, 255, 20),
                     VKR_RGBA(255, 255, 255, 0));
    vkr_image_reflection(r, image, cx - w * 0.5f, cy + b, w, h, left, right, 0.24f, shade(level, 70));

    if (drawn && d < 0.04f) {
        /* the drawn covers leave room on the right for the name */
        float x = cx - w * 0.5f + w * 0.44f, y = cy - h * 0.5f + h * 0.19f;
        ui_wrap(r, VKR_SANS_BOLD, 38, x, y, w * 0.52f, 4, WHITE, m->title);
    }
    if (m->favourite)
        ui_star(r, cx + w * 0.5f - 16.0f, cy - h * 0.5f / right + 4.0f, 20.0f * scale, ACCENT);
}

void
flow_draw(struct app *a, struct vkr *r)
{
    char line[320], name[260];
    if (!a->art_loaded)
        load_art(a, r);
    if (!a->mine_count)
        return;
    take_covers(a, r);
    want_covers(a);

    /* glide towards the chosen tape, the short way round the ring */
    float target = (float)a->mine_row, delta = target - a->flow_at, count = (float)a->mine_count;
    if (delta > count * 0.5f) delta -= count;
    if (delta < -count * 0.5f) delta += count;
    float dt = (float)(a->now - a->flow_time);
    a->flow_time = a->now;
    if (dt > 0.25f || fabsf(delta) > 7.0f) {
        a->flow_at = target;
        delta = 0;
    } else {
        float move = delta * (dt * 11.0f > 1.0f ? 1.0f : dt * 11.0f);
        a->flow_at += move;
        delta -= move;
        if (a->flow_at < 0) a->flow_at += count;
        if (a->flow_at >= count) a->flow_at -= count;
    }

    vkr_glow(r, VKR_W * 0.5f, MIDDLE_Y, 520.0f, VKR_RGBA(60, 90, 200, 70), 0.35f);
    /* the shelf */
    vkr_rect_grad(r, 0, FLOOR_Y + 19.0f, VKR_W, 150.0f, VKR_RGBA(40, 44, 70, 90), VKR_RGBA(4, 4, 9, 0));

    /* farthest first, so the middle one is on top; with few files each shows once */
    int each = (a->mine_count - 1) / 2, other = a->mine_count / 2;
    for (int ring = SHOWN; ring >= 0; ring--)
        for (int s = -1; s <= 1; s += 2) {
            int offset = s * ring;
            if ((ring == 0 && s > 0) || (offset < 0 && ring > each) || (offset > 0 && ring > other))
                continue;
            draw_tape(a, r, wrap(a->mine_row + offset, a->mine_count), (float)offset + delta);
        }

    struct mine const *m = &a->mine[a->mine_row];
    ui_fit(r, VKR_SANS_BOLD, 46, 1500, m->title, name, sizeof(name));
    ui_text_centre(r, VKR_SANS_BOLD, 46, VKR_W * 0.5f, 842, WHITE, name);
    int index = a->db && title_of(m) ? db_find(a->db, title_of(m)) : -1;
    char const *from = m->kind == MINE_USB     ? "From your USB stick"
                       : m->kind == MINE_BASIC ? "Type at the BASIC prompt"
                       : m->kind == MINE_WELCOME ? "Our keyboard check"
                       : m->kind == MINE_DOWNLOAD ? "Downloaded" : "Your file";
    if (index >= 0) {
        struct db_entry const *e = db_get(a->db, index);
        if (e->year)
            snprintf(line, sizeof(line), "%u   %.60s   %.40s   %s", e->year, e->publisher, e->genre, from);
        else
            snprintf(line, sizeof(line), "%.60s   %.40s   %s", e->publisher, e->genre, from);
    } else {
        snprintf(line, sizeof(line), "%s", from);
    }
    ui_fit(r, VKR_SANS, 28, 1700, line, name, sizeof(name));
    ui_text_centre(r, VKR_SANS, 28, VKR_W * 0.5f, 912, DIM, name);
    snprintf(line, sizeof(line), "%d of %d", a->mine_row + 1, a->mine_count);
    ui_text_centre(r, VKR_MONO, 22, VKR_W * 0.5f, 968, FAINT, line);
}
