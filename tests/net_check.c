/*
 * The real TLS client against a local server with its own test certificate: a good download, a
 * missing file, a size limit, an untrusted certificate, and nobody listening.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../ps5/net/fetch.h"
#include "../ps5/net/net.h"

static int failures;

static void quiet(char const *fmt, ...) { (void)fmt; }

static void
check(int ok, char const *what, char const *why)
{
    printf("[test] https: %s: %s%s%s\n", what, ok ? "ok" : "FAILED", ok ? "" : " - ", ok ? "" : why);
    failures += !ok;
}

/* net_check <good port> <untrusted port> <test-ca.pem> */
int
main(int argc, char **argv)
{
    if (argc < 4)
        return 2;
    static char pem[8192];
    FILE *f = fopen(argv[3], "r");
    if (!f || !fread(pem, 1, sizeof(pem) - 1, f))
        return 2;
    fclose(f);
    net_start(quiet);
    net_add_test_root(pem);

    char url[200], error[160];
    uint8_t *data = NULL;
    size_t len = 0;
    volatile size_t received = 0;
    snprintf(url, sizeof(url), "https://localhost:%s/file.bin", argv[1]);
    int rc = net_get(url, 1 << 20, &data, &len, &received, error, sizeof(error));
    int same = rc == 200 && len == 100000 && received == 100000;
    for (size_t i = 0; same && i < len; i++)
        same = data[i] == (uint8_t)(i * 7);
    check(same, "downloads a file over TLS", error);
    free(data);
    rc = net_get(url, 5000, &data, &len, NULL, error, sizeof(error));
    check(rc != 200 && !data && strstr(error, "too large"), "enforces the size limit", error);
    snprintf(url, sizeof(url), "https://localhost:%s/missing", argv[1]);
    rc = net_get(url, 1 << 20, &data, &len, NULL, error, sizeof(error));
    check(rc == 404 && !data, "reports a missing file", error);
    snprintf(url, sizeof(url), "https://localhost:%s/file.bin", argv[2]);
    rc = net_get(url, 1 << 20, &data, &len, NULL, error, sizeof(error));
    check(rc < 0 && !data, "refuses an untrusted certificate", error);
    printf("  (%s)\n", error);
    rc = net_get("https://localhost:1/x", 1000, &data, &len, NULL, error, sizeof(error));
    check(rc < 0 && error[0], "reports a server that is not there", error);

    fetch_url("/pub/a b+c#%(d).tap.zip", url, sizeof(url));
    check(!strcmp(url, "https://spectrumcomputing.co.uk/pub/a%20b%2Bc%23%25(d).tap.zip"), "builds addresses", url);
    return failures != 0;
}
