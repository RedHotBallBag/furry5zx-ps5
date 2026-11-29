/*
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "image.h"

#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_GIF
#define STBI_MAX_DIMENSIONS 8192
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include "../gfx/third_party/stb_image.h"

uint32_t *
image_decode(uint8_t const *data, size_t len, int *w, int *h)
{
    int comp;
    *w = *h = 0;
    if (len > (16u << 20) || !stbi_info_from_memory(data, (int)len, w, h, &comp) || (long)*w * *h > 24000000)
        return NULL;
    return (uint32_t *)stbi_load_from_memory(data, (int)len, w, h, &comp, 4);
}
