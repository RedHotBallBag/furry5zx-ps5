/*
 * PNG, JPEG and GIF pictures to RGBA pixels.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

/* The caller frees the pixels. NULL if it is not a picture we can read, or an absurdly large one. */
uint32_t *image_decode(uint8_t const *data, size_t len, int *w, int *h);
