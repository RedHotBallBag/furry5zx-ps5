/*
 * Stand-in for the TR-DOS floppy controller, which may not be distributed: no drive answers.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

enum { NUM_FDI_DRIVES = 4 };
enum { FMT_AUTO, FMT_IMG, FMT_MGT, FMT_TRD, FMT_FDI, FMT_SCL, FMT_HOBETA };
enum { WD1793_COMMAND, WD1793_STATUS = 0, WD1793_TRACK = 1, WD1793_SECTOR = 2, WD1793_DATA = 3, WD1793_SYSTEM = 4 };
enum { WD1793_KEEP, WD1793_INIT, WD1793_EJECT };
/* command bits the DISCiPLE code masks off */
enum { C_SIDECOMP = 0x02, C_SIDE = 0x08 };

typedef struct { int format; } FDIDisk;
typedef struct { unsigned char Drive, Side; int Wait; } WD1793;

static inline void Reset1793(WD1793 *d, FDIDisk *disks, int how) { (void)d; (void)disks; (void)how; }
static inline unsigned char (Read1793)(WD1793 *d, int reg) { (void)d; (void)reg; return 0xff; }
static inline void Write1793(WD1793 *d, int reg, int value) { (void)d; (void)reg; (void)value; }
static inline int LoadFDI(FDIDisk *d, const char *file, int format) { (void)d; (void)file; (void)format; return 0; }
