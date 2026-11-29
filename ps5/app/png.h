/*
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Writes an RGBA picture as a PNG, each pixel `scale` times as large. */
bool png_write(char const *path, uint32_t const *rgba, int w, int h, int scale);
