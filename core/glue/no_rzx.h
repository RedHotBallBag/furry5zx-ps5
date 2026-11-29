/*
 * Stand-in for the RZX input-recording library, whose licence does not clearly allow changed copies
 * to be passed on: recordings are never loaded and nothing is replayed.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

enum { RZX_IDLE, RZX_PLAYBACK, RZX_RECORD };
static struct { int mode; } rzx;
static int rzx_last_port;

static inline int rzx_get_input(void) { return -1; }
static inline void rzx_store_input(unsigned char value) { (void)value; }
static inline void RZX_reset(void) {}
static inline void RZX_tick(void) {}
static inline int RZX_load(const void *ptr, int len) { (void)ptr; (void)len; return 0; }
