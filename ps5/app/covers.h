/*
 * Cover art for the tapes: fetched from the site (and kept), decoded and sized on a thread of its
 * own, so browsing stays smooth.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Every case is the same landscape shape, and each picture is stretched to cover it. */
#define COVER_W 640
#define COVER_H 450

struct cover_want {
    uint32_t id;
    char server[300]; /* the picture's path on the site */
    char file[700];   /* where to keep it */
};

void covers_start(void (*log)(char const *fmt, ...), bool threaded);
void covers_tick(void); /* one cover, when not threaded */
void covers_stop(void);
/* The covers worth having now, most wanted first. Replaces the earlier list. */
void covers_want(struct cover_want const *want, int count);
/* Hands over one finished picture (COVER_W x COVER_H, free() it); false when there is none. */
bool covers_take(uint32_t *id, uint32_t **pixels);
/* The picture was dropped by the app: it may be made again. */
void covers_forget(uint32_t id);
/* Stretches a picture over the whole cover: nothing cut off, no borders. */
void covers_fit(uint32_t const *in, int w, int h, uint32_t *out);
