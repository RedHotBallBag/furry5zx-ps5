/*
 * Game extras: instructions, maps, cheats and pictures from the database's file list, fetched
 * when asked for and kept on the console.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "app_int.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "image.h"

#define VIEW_W 1200
#define VIEW_H 840
#define TEXT_ROWS 27
#define MAX_TEXT_LINES 4000

/* ---------------------------------------------------------------- state */

static void
content_drop(struct app *a)
{
    struct extras *x = &a->extras;
    free(x->text);
    free(x->lines);
    free(x->picture);
    x->text = NULL;
    x->lines = NULL;
    x->picture = NULL;
    x->line_count = x->scroll = x->pic_w = x->pic_h = x->trainer_count = x->cheat_row = 0;
    x->ready = x->failed = false;
    x->view_stale = true;
}

static char const *
kind_name(int kind)
{
    switch (kind) {
    case DB_EX_INSTRUCTIONS: return "Instructions";
    case DB_EX_CHEATS: return "Cheats";
    case DB_EX_MAP: return "Map";
    case DB_EX_LOADING: return "Loading screen";
    case DB_EX_RUNNING: return "In-game screen";
    case DB_EX_COVER: return "Cover";
    default: return "File";
    }
}

static void
request(struct app *a)
{
    struct extras *x = &a->extras;
    content_drop(a);
    x->focus = false;
    if (x->row >= x->count)
        return;
    char const *server = x->file[x->row].path;
    char const *base = strrchr(server, '/');
    char dir[400];
    snprintf(dir, sizeof(dir), "%s/art/%u", a->env.data_dir, x->id);
    mkdir(dir, 0777);
    snprintf(x->local, sizeof(x->local), "%s/%.200s", dir, base ? base + 1 : "file");
    fetch_request_file(server, x->local);
}

void
extras_open(struct app *a, uint32_t id)
{
    struct extras *x = &a->extras;
    int index = a->db && id ? db_find(a->db, id) : -1;
    if (index < 0) {
        app_toast(a, "This file is not in the games database");
        return;
    }
    content_drop(a);
    x->id = id;
    x->count = db_extras(a->db, index, x->file, MAX_EXTRAS);
    if (!x->count) {
        app_toast(a, "Nothing extra is held for this title");
        return;
    }
    x->row = x->top = 0;
    x->from = a->screen;
    app_go(a, SC_EXTRAS);
    request(a);
}

/* -------------------------------------------------------------- content */

static uint8_t *
slurp(char const *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    long n = 0;
    uint8_t *data = NULL;
    if (!f)
        return NULL;
    if (!fseek(f, 0, SEEK_END) && (n = ftell(f)) > 0 && n < (8 << 20) && !fseek(f, 0, SEEK_SET)) {
        data = calloc(1, (size_t)n + 2);
        if (data && fread(data, 1, (size_t)n, f) != (size_t)n) {
            free(data);
            data = NULL;
        }
    }
    fclose(f);
    *len = data ? (size_t)n : 0;
    return data;
}

/* Plain text, wrapped to the panel. Bytes that are not printable ASCII become spaces or '?'. */
static void
make_text(struct app *a, struct vkr *r, uint8_t const *data, size_t len)
{
    struct extras *x = &a->extras;
    x->text = calloc(1, len * 2 + MAX_TEXT_LINES);
    x->lines = calloc(MAX_TEXT_LINES, sizeof(char *));
    if (!x->text || !x->lines)
        return;
    char *out = x->text, *line = out;
    int column = 0;
    float width = 0, space_at_width = 0;
    char *space = NULL;
    for (size_t i = 0; i <= len && x->line_count < MAX_TEXT_LINES - 1; i++) {
        unsigned char c = i < len ? data[i] : '\n';
        if (c == '\r')
            continue;
        if (c == '\t')
            c = ' ';
        if (c >= 0x80) {
            if ((c & 0xc0) == 0x80)
                continue; /* the rest of a UTF-8 character */
            c = '?';
        }
        if (c == '\n') {
            *out++ = 0;
            x->lines[x->line_count++] = line;
            line = out;
            column = 0;
            width = 0;
            space = NULL;
            continue;
        }
        if (c < 32)
            continue;
        char one[2] = {(char)c, 0};
        float w = vkr_text_width(r, VKR_MONO, 22, one);
        if (width + w > VIEW_W - 20 || column > 150) {
            if (space) { /* break at the last space */
                *space = 0;
                x->lines[x->line_count++] = line;
                line = space + 1;
                width -= space_at_width;
                column = (int)(out - line);
                space = NULL;
            } else {
                *out++ = 0;
                x->lines[x->line_count++] = line;
                line = out;
                width = 0;
                column = 0;
            }
        }
        if (c == ' ') {
            space = out;
            space_at_width = width + w;
        }
        *out++ = (char)c;
        width += w;
        column++;
    }
}

/* A cheat file: "Nname", then "M bank address value old" lines, the last one marked Z; "Y" ends. */
static void
parse_cheats(struct app *a, char const *p)
{
    struct extras *x = &a->extras;
    struct trainer *t = NULL;
    while (*p) {
        char line[200];
        size_t n = strcspn(p, "\r\n");
        snprintf(line, sizeof(line), "%.*s", (int)(n < sizeof(line) - 1 ? n : sizeof(line) - 1), p);
        p += n;
        while (*p == '\r' || *p == '\n')
            p++;
        if (line[0] == 'Y')
            break;
        if (line[0] == 'N') {
            if (x->trainer_count >= EMU_TRAINERS)
                break;
            t = &x->trainer[x->trainer_count];
            memset(t, 0, sizeof(*t));
            snprintf(t->name, sizeof(t->name), "%s", line + 1);
            continue;
        }
        if (!t || (line[0] != 'M' && line[0] != 'Z'))
            continue;
        int bank, address, value, old;
        if (sscanf(line + 1, "%d %d %d %d", &bank, &address, &value, &old) != 4 || address < 0 || address > 65535 ||
            bank < 0 || bank > 15)
            t->unusable = true;
        else if (value > 255) /* asks the player for a number: not supported */
            t->unusable = true;
        else if (t->count < EMU_TRAINER_POKES)
            t->poke[t->count++] = (struct emu_poke){(uint8_t)bank, (uint16_t)address, (uint8_t)value};
        else
            t->unusable = true;
        if (line[0] == 'Z') {
            if (t->count && !t->unusable)
                x->trainer_count++;
            t = NULL;
        }
    }
}

static void
make_picture(struct app *a, uint8_t const *data, size_t len)
{
    struct extras *x = &a->extras;
    if (len == SCREEN_BYTES) { /* a Spectrum screen */
        x->pic_w = 256;
        x->pic_h = 192;
        x->picture = malloc(256 * 192 * 4);
        if (x->picture)
            home_screen_pixels(data, x->picture);
    } else {
        x->picture = image_decode(data, len, &x->pic_w, &x->pic_h);
    }
    if (!x->picture)
        return;
    /* start with the whole picture in view */
    float fit_w = (float)VIEW_W / (float)x->pic_w, fit_h = (float)VIEW_H / (float)x->pic_h;
    x->fit = fit_w < fit_h ? fit_w : fit_h;
    x->zoom = x->fit;
    x->cx = (float)x->pic_w * 0.5f;
    x->cy = (float)x->pic_h * 0.5f;
}

static void
take_content(struct app *a, struct vkr *r)
{
    struct extras *x = &a->extras;
    size_t len;
    uint8_t *data = slurp(x->local, &len);
    x->ready = data != NULL;
    x->failed = !data;
    if (!data)
        return;
    switch (x->file[x->row].kind) {
    case DB_EX_INSTRUCTIONS: make_text(a, r, data, len); x->failed = !x->line_count; break;
    case DB_EX_CHEATS: parse_cheats(a, (char const *)data); x->failed = !x->trainer_count; break;
    default: make_picture(a, data, len); x->failed = !x->picture; break;
    }
    free(data);
    x->view_stale = true;
}

/* The part of the picture in view, drawn into a texture of the panel's size. */
static void
make_view(struct app *a, struct vkr *r)
{
    struct extras *x = &a->extras;
    static uint32_t view[VIEW_W * VIEW_H];
    static int column[VIEW_W];
    float step = 1.0f / x->zoom;
    float left = x->cx - VIEW_W * 0.5f * step, top = x->cy - VIEW_H * 0.5f * step;
    for (int i = 0; i < VIEW_W; i++) {
        float s = left + (float)i * step;
        column[i] = s >= 0 && s < (float)x->pic_w ? (int)s : -1;
    }
    for (int j = 0; j < VIEW_H; j++) {
        float s = top + (float)j * step;
        uint32_t *out = view + j * VIEW_W;
        if (s < 0 || s >= (float)x->pic_h) {
            memset(out, 0, VIEW_W * 4);
            continue;
        }
        uint32_t const *in = x->picture + (size_t)(int)s * (size_t)x->pic_w;
        for (int i = 0; i < VIEW_W; i++)
            out[i] = column[i] >= 0 ? in[column[i]] | 0xff000000u : 0;
    }
    if (x->view_image <= 0)
        x->view_image = vkr_image_create(r, VIEW_W, VIEW_H, view);
    else
        vkr_image_update(r, x->view_image, view);
    x->view_stale = false;
}

/* ---------------------------------------------------------------- input */

static bool
this_game_runs(struct app const *a)
{
    return a->game_id == a->extras.id && a->extras.from != SC_HOME;
}

void
extras_input(struct app *a, struct nav const *n, uint32_t held)
{
    struct extras *x = &a->extras;
    int kind = x->row < x->count ? x->file[x->row].kind : 0;
    if (!x->focus) {
        int before = x->row;
        if (n->up) x->row = (x->row + x->count - 1) % x->count;
        if (n->down) x->row = (x->row + 1) % x->count;
        if (x->row != before)
            request(a);
        else if ((n->ok || n->right) && x->ready && !x->failed)
            x->focus = true;
        if (n->back || n->menu || n->extras) {
            content_drop(a);
            app_go(a, x->from);
        }
        return;
    }
    if (n->back || n->menu) {
        x->focus = false;
        return;
    }
    if (kind == DB_EX_INSTRUCTIONS) {
        if (n->up) x->scroll -= 1;
        if (n->down) x->scroll += 1;
        if (n->left || n->page_up) x->scroll -= TEXT_ROWS - 2;
        if (n->right || n->page_down) x->scroll += TEXT_ROWS - 2;
        if (x->scroll > x->line_count - TEXT_ROWS) x->scroll = x->line_count - TEXT_ROWS;
        if (x->scroll < 0) x->scroll = 0;
    } else if (kind == DB_EX_CHEATS) {
        if (n->up) x->cheat_row = (x->cheat_row + x->trainer_count - 1) % x->trainer_count;
        if (n->down) x->cheat_row = (x->cheat_row + 1) % x->trainer_count;
        if (n->ok) {
            if (!this_game_runs(a)) {
                app_toast(a, "Start the game first, then switch cheats on from its menu");
                return;
            }
            bool on = !a->cheat_on[x->cheat_row];
            a->cheat_on[x->cheat_row] = on;
            emu_cheat(x->cheat_row, on, x->trainer[x->cheat_row].poke, x->trainer[x->cheat_row].count);
            app_toast(a, on ? "Cheat on" : "Cheat off");
        }
    } else if (x->picture) {
        /* zoom with L2 / R2 or Page keys, move by holding a direction */
        float before = x->zoom, step = 22.0f / x->zoom;
        if (n->page_down || n->ok) x->zoom *= 1.5f;
        if (n->page_up) x->zoom /= 1.5f;
        if (x->zoom < x->fit) x->zoom = x->fit;
        if (x->zoom > x->fit * 24.0f) x->zoom = x->fit * 24.0f;
        float cx = x->cx, cy = x->cy;
        if ((held & PAD_LEFT) || n->left) x->cx -= step;
        if ((held & PAD_RIGHT) || n->right) x->cx += step;
        if ((held & PAD_UP) || n->up) x->cy -= step;
        if ((held & PAD_DOWN) || n->down) x->cy += step;
        x->cx = x->cx < 0 ? 0 : x->cx > (float)x->pic_w ? (float)x->pic_w : x->cx;
        x->cy = x->cy < 0 ? 0 : x->cy > (float)x->pic_h ? (float)x->pic_h : x->cy;
        x->view_stale |= before != x->zoom || cx != x->cx || cy != x->cy;
    }
}

/* ---------------------------------------------------------------- drawing */

void
extras_draw(struct app *a, struct vkr *r)
{
    struct extras *x = &a->extras;
    char text[300];
    struct fetch_file f;
    fetch_file_status(&f);
    if (!x->ready && !x->failed && !strcmp(f.dest, x->local)) {
        if (f.state == FETCH_DONE)
            take_content(a, r);
        else if (f.state == FETCH_FAILED)
            x->failed = true;
    }
    if (x->picture && x->view_stale)
        make_view(a, r);

    vkr_rect_grad(r, 0, 0, VKR_W, VKR_H, VKR_RGB(14, 15, 26), VKR_RGB(4, 4, 9));
    ui_stripes(r, 1730, 0, 34, 112);
    vkr_text(r, VKR_SANS_BOLD, 46, 58, 34, WHITE, "Game extras");
    int index = a->db ? db_find(a->db, x->id) : -1;
    if (index >= 0) {
        ui_fit(r, VKR_SANS, 28, 1200, db_get(a->db, index)->title, text, sizeof(text));
        vkr_text(r, VKR_SANS, 28, 400, 52, ACCENT, text);
    }
    vkr_rrect(r, 54, 130, 530, 886, 18, PANEL);
    x->top = x->row < x->top ? x->row : x->row >= x->top + 15 ? x->row - 14 : x->top;
    int seen[16] = {0};
    for (int i = 0; i < x->count; i++) {
        int kind = x->file[i].kind, number = ++seen[kind & 15], total = 0;
        for (int k = 0; k < x->count; k++)
            total += x->file[k].kind == kind;
        if (i < x->top || i >= x->top + 15)
            continue;
        float y = 154.0f + (float)(i - x->top) * 56.0f;
        bool on = i == x->row;
        if (on)
            vkr_rrect(r, 74, y - 8, 490, 50, 10, x->focus ? VKR_RGB(120, 100, 30) : ACCENT);
        if (total > 1)
            snprintf(text, sizeof(text), "%s %d", kind_name(kind), number);
        else
            snprintf(text, sizeof(text), "%s", kind_name(kind));
        vkr_text(r, on ? VKR_SANS_BOLD : VKR_SANS, 29, 96, y, on && !x->focus ? INK_DARK : WHITE, text);
    }

    vkr_rrect(r, 606, 130, 1260, 886, 18, x->focus ? VKR_RGB(26, 28, 42) : PANEL);
    float const px = 636.0f, py = 152.0f;
    int kind = x->row < x->count ? x->file[x->row].kind : 0;
    char const *hint = "Up and Down: choose     Enter / Cross: open     Esc / Circle: back";
    if (x->failed) {
        ui_text_centre(r, VKR_SANS, 30, 1236, 540, BAD,
                       f.state == FETCH_FAILED && f.error[0] ? f.error : "This file could not be shown");
    } else if (!x->ready) {
        ui_text_centre(r, VKR_SANS, 30, 1236, 540, DIM, "Fetching...");
    } else if (kind == DB_EX_INSTRUCTIONS) {
        for (int i = 0; i < TEXT_ROWS && x->scroll + i < x->line_count; i++)
            vkr_text(r, VKR_MONO, 22, px, py + (float)i * 31.0f, WHITE, x->lines[x->scroll + i]);
        if (x->focus)
            hint = "Up and Down: scroll     Left and Right: page     Esc / Circle: back";
    } else if (kind == DB_EX_CHEATS) {
        for (int i = 0; i < x->trainer_count && i < 15; i++) {
            int at = i + (x->cheat_row >= 15 ? x->cheat_row - 14 : 0);
            float y = py + (float)i * 52.0f;
            bool on = x->focus && at == x->cheat_row;
            if (on)
                vkr_rrect(r, px - 10, y - 8, 1200, 48, 10, ACCENT);
            vkr_ring(r, px + 6, y + 2, 28, 28, 6, 3, on ? INK_DARK : DIM);
            if (a->cheat_on[at] && this_game_runs(a))
                vkr_rrect(r, px + 12, y + 8, 16, 16, 3, on ? INK_DARK : GOOD);
            ui_fit(r, VKR_SANS, 28, 1100, x->trainer[at].name, text, sizeof(text));
            vkr_text(r, VKR_SANS, 28, px + 54, y, on ? INK_DARK : WHITE, text);
        }
        if (!this_game_runs(a))
            vkr_text(r, VKR_SANS, 24, px, 960, DIM, "Start the game, then open this from its menu to switch cheats on.");
        if (x->focus)
            hint = "Enter / Cross: switch on or off     Esc / Circle: back";
    } else if (x->view_image > 0) {
        vkr_image(r, x->view_image, px, py, VIEW_W, VIEW_H, 0.0f, VKR_RGB(255, 255, 255));
        if (x->focus)
            hint = "R2 / Cross: closer     L2: further     D-pad: move     Esc / Circle: back";
    }
    vkr_text(r, VKR_SANS, 22, 62, 1036, DIM, hint);
}
