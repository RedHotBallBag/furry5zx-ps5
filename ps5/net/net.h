/*
 * HTTPS downloads.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void net_start(void (*log)(char const *fmt, ...));
/*
 * GET an https:// address into memory, at most max bytes. Returns the HTTP status (200 is success),
 * or a value below zero, with a short reason in error. On 200 *data is the body (free() it).
 * *received counts bytes as they arrive (may be NULL). One request at a time.
 */
int net_get(char const *url, size_t max, uint8_t **data, size_t *len, volatile size_t *received, char *error,
            size_t error_cap);
/* From another thread: ends the request in flight. */
void net_abort(void);
/* Tests only: trust one more certificate authority (PEM). Before the first request. */
bool net_add_test_root(char const *pem);

#ifdef __cplusplus
}
#endif
