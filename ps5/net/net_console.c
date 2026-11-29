/*
** The console's networking pieces for the downloads (from emberSX).
** DNS and the non-blocking socket option follow LaunchBum's console_curl.c / dns.cpp, which run on this console:
**  - names resolve through sceNetResolver on the calling thread; jailbroken consoles sometimes answer 0.0.0.0 or
**    127.0.0.1 for names they block, so an unusable answer is retried against a public DNS server over UDP;
**  - in a sandboxed title the console's libc refuses fcntl() on sockets, whose non-blocking mode is a socket option.
*/
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "net_console.h"

int sceNetPoolCreate(char const *name, int size, int flags);
int sceNetPoolDestroy(int pool);
int sceNetResolverCreate(char const *name, int pool, int flags);
int sceNetResolverStartNtoa(int resolver, char const *hostname, struct in_addr *address, int timeout, int retry, int flags);
int sceNetResolverDestroy(int resolver);

#define SO_NBIO_CONSOLE 0x1200

static bool
usable_public_ipv4(uint32_t a /* host order */)
{
    unsigned b0 = a >> 24, b1 = (a >> 16) & 255;
    if (a == 0 || b0 == 0 || b0 == 127 || b0 == 10 || b0 >= 224)
        return false;
    if (b0 == 192 && b1 == 168)
        return false;
    if (b0 == 172 && b1 >= 16 && b1 <= 31)
        return false;
    if (b0 == 169 && b1 == 254)
        return false;
    if (b0 == 100 && b1 >= 64 && b1 <= 127)
        return false;
    return true;
}

static size_t
dns_build_query(char const *host, uint8_t *out, size_t cap)
{
    size_t name_len = strlen(host), pos = 12;
    char const *label = host;
    if (name_len == 0 || name_len > 253 || cap < 12 + name_len + 2 + 4)
        return 0;
    memset(out, 0, 12);
    out[0] = 0x48;
    out[1] = 0x44;
    out[2] = 0x01; /* recursion desired */
    out[5] = 1;    /* one question */
    for (;;) {
        char const *dot = strchr(label, '.');
        size_t len = dot ? (size_t)(dot - label) : strlen(label);
        if (len == 0 || len > 63)
            return 0;
        out[pos++] = (uint8_t)len;
        memcpy(out + pos, label, len);
        pos += len;
        if (!dot)
            break;
        label = dot + 1;
    }
    out[pos++] = 0;
    out[pos++] = 0; out[pos++] = 1; /* type A */
    out[pos++] = 0; out[pos++] = 1; /* class IN */
    return pos;
}

static size_t
skip_name(uint8_t const *d, size_t size, size_t pos)
{
    for (int guard = 0; guard < 128; guard++) {
        unsigned len;
        if (pos >= size)
            return 0;
        len = d[pos];
        if (len == 0)
            return pos + 1;
        if ((len & 0xc0) == 0xc0)
            return pos + 2 <= size ? pos + 2 : 0;
        if ((len & 0xc0) != 0)
            return 0;
        pos += 1 + len;
    }
    return 0;
}

static bool
dns_parse_response(uint8_t const *d, size_t size, uint32_t *addr_host)
{
    unsigned questions, answers;
    size_t pos = 12;
    if (size < 12 || d[0] != 0x48 || d[1] != 0x44 || !(d[2] & 0x80) || (d[3] & 0x0f) != 0)
        return false;
    questions = (unsigned)(d[4] << 8) | d[5];
    answers = (unsigned)(d[6] << 8) | d[7];
    for (unsigned i = 0; i < questions; i++) {
        pos = skip_name(d, size, pos);
        if (!pos || pos + 4 > size)
            return false;
        pos += 4;
    }
    for (unsigned i = 0; i < answers; i++) {
        unsigned type, rdlen;
        pos = skip_name(d, size, pos);
        if (!pos || pos + 10 > size)
            return false;
        type = (unsigned)(d[pos] << 8) | d[pos + 1];
        rdlen = (unsigned)(d[pos + 8] << 8) | d[pos + 9];
        pos += 10;
        if (pos + rdlen > size)
            return false;
        if (type == 1 && rdlen == 4) {
            uint32_t a = ((uint32_t)d[pos] << 24) | ((uint32_t)d[pos + 1] << 16) | ((uint32_t)d[pos + 2] << 8) | d[pos + 3];
            if (usable_public_ipv4(a)) {
                *addr_host = a;
                return true;
            }
        }
        pos += rdlen;
    }
    return false;
}

static bool
public_dns(char const *host, uint32_t *ip_be)
{
    static uint32_t const servers[2] = {0x01010101u, 0x08080808u}; /* 1.1.1.1, 8.8.8.8 (host order) */
    uint8_t q[300], resp[1500];
    size_t ql = dns_build_query(host, q, sizeof(q));
    if (!ql)
        return false;
    for (int i = 0; i < 2; i++) {
        struct sockaddr_in sa;
        struct pollfd p;
        uint32_t a;
        ssize_t n;
        int fd = socket(AF_INET, SOCK_DGRAM, 0);
        if (fd < 0)
            return false;
        memset(&sa, 0, sizeof(sa));
        sa.sin_family = AF_INET;
        sa.sin_port = htons(53);
        sa.sin_addr.s_addr = htonl(servers[i]);
        if (sendto(fd, q, ql, 0, (struct sockaddr *)&sa, sizeof(sa)) == (ssize_t)ql) {
            p.fd = fd;
            p.events = POLLIN;
            p.revents = 0;
            if (poll(&p, 1, 2000) == 1 && (n = recv(fd, resp, sizeof(resp), 0)) > 0 && dns_parse_response(resp, (size_t)n, &a)) {
                close(fd);
                *ip_be = htonl(a);
                return true;
            }
        }
        close(fd);
    }
    return false;
}

bool
net_console_resolve(char const *host, uint32_t *ip_be)
{
    struct in_addr addr;
    int pool = sceNetPoolCreate("furry5zx_dns", 16 * 1024, 0);
    bool ok = false;
    if (pool >= 0) {
        int rid = sceNetResolverCreate("furry5zx_dns", pool, 0);
        if (rid >= 0) {
            memset(&addr, 0, sizeof(addr));
            if (sceNetResolverStartNtoa(rid, host, &addr, 5000000, 2, 0) >= 0 && usable_public_ipv4(ntohl(addr.s_addr))) {
                *ip_be = addr.s_addr;
                ok = true;
            }
            sceNetResolverDestroy(rid);
        }
        sceNetPoolDestroy(pool);
    }
    if (!ok)
        ok = public_dns(host, ip_be);
    return ok;
}

bool
net_console_nonblock(int fd)
{
    int fl = fcntl(fd, F_GETFL, 0);
    if (fl >= 0 && fcntl(fd, F_SETFL, fl | O_NONBLOCK) == 0)
        return true;
    {
        int on = 1;
        return setsockopt(fd, SOL_SOCKET, SO_NBIO_CONSOLE, &on, sizeof(on)) == 0;
    }
}
