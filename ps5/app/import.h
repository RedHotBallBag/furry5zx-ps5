/*
 * Import from USB: finds every Spectrum file on the plugged-in drives, whatever folder it is in, and
 * copies it into the games folder. On a thread of its own, so the screen stays alive.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>

/* a stick is at F5_USB_ROOT followed by its number: /mnt/usb0 and so on */
#ifndef F5_USB_ROOT
#define F5_USB_ROOT "/mnt/usb"
#endif
#define USB_PORTS 8

struct import_status {
    bool running;  /* started and not yet put away with import_end() */
    bool done;     /* nothing more will happen */
    bool stopped;  /* given up on request */
    int drives;    /* sticks that could be read */
    int found;     /* Spectrum files on them */
    int copied;
    int had;       /* already in the games folder */
    int failed;    /* could not be copied */
};

/* threaded false: all the work happens in the first import_tick() (tests). */
void import_start(char const *usb_root, char const *games_dir, void (*log)(char const *fmt, ...), bool threaded);
void import_tick(void);
void import_status(struct import_status *out);
void import_cancel(void);
/* Waits for the work to finish (cancel first to hurry it) and forgets it. */
void import_end(void);
