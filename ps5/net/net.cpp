/*
 * The C face of the TLS client (fe_https, from PS5SX2) and the parts it needs from the system:
 * name look-up, a TCP connection and random numbers. The connection and random-number code follows
 * fe_https_ps5.cpp (Copyright (C) 2026 swordpdf); a title may not use fcntl on sockets, so the
 * non-blocking mode and DNS come from net_console.c.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "net.h"
#include "fe_https.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#ifdef NET_HOST
#include <netdb.h>
#else
#include <sys/sysctl.h>
#include <sys/types.h>
extern "C" {
#include "net_console.h"
}
#define SO_NBIO_CONSOLE 0x1200
#endif

namespace
{
	void (*g_log)(char const *fmt, ...);
	std::unique_ptr<fe::HttpsClient> g_client;
	std::mutex g_once;
	std::string g_test_root;
	bool g_ready = false;

	bool Resolve(const std::string& host, in_addr& addr)
	{
		if (inet_pton(AF_INET, host.c_str(), &addr) == 1)
			return true;
#ifdef NET_HOST
		addrinfo hints{}, *found = nullptr;
		hints.ai_family = AF_INET;
		hints.ai_socktype = SOCK_STREAM;
		if (getaddrinfo(host.c_str(), nullptr, &hints, &found) != 0 || !found)
			return false;
		addr = reinterpret_cast<sockaddr_in*>(found->ai_addr)->sin_addr;
		freeaddrinfo(found);
		return true;
#else
		uint32_t ip = 0;
		if (!net_console_resolve(host.c_str(), &ip))
			return false;
		addr.s_addr = ip;
		return true;
#endif
	}

	bool SetBlocking(int fd, bool blocking)
	{
		const int flags = fcntl(fd, F_GETFL, 0);
		if (flags >= 0 && fcntl(fd, F_SETFL, blocking ? flags & ~O_NONBLOCK : flags | O_NONBLOCK) == 0)
			return true;
#ifdef NET_HOST
		return false;
#else
		const int on = blocking ? 0 : 1;
		return setsockopt(fd, SOL_SOCKET, SO_NBIO_CONSOLE, &on, sizeof(on)) == 0;
#endif
	}

	int Connect(const std::string& host, uint16_t port, int timeout_ms, int io_ms, std::string& error)
	{
		in_addr addr{};
		if (!Resolve(host, addr))
		{
			error = "cannot find " + host + " (is the console online?)";
			return -1;
		}
		const int fd = socket(AF_INET, SOCK_STREAM, 0);
		if (fd < 0)
		{
			error = "no socket";
			return -1;
		}
#ifdef SO_NOSIGPIPE
		const int one = 1;
		setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
		sockaddr_in sa{};
		sa.sin_family = AF_INET;
		sa.sin_port = htons(port);
		sa.sin_addr = addr;
		const bool timed = SetBlocking(fd, false);
		int rc = connect(fd, reinterpret_cast<const sockaddr*>(&sa), sizeof(sa));
		if (rc != 0 && timed && errno == EINPROGRESS)
		{
			pollfd p{fd, POLLOUT, 0};
			if (poll(&p, 1, timeout_ms) == 1)
			{
				int so_error = 0;
				socklen_t len = sizeof(so_error);
				getsockopt(fd, SOL_SOCKET, SO_ERROR, &so_error, &len);
				rc = so_error == 0 ? 0 : -1;
				errno = so_error;
			}
			else
				errno = ETIMEDOUT;
		}
		if (rc != 0)
		{
			error = "no connection to " + host + " (error " + std::to_string(errno) + ")";
			close(fd);
			return -1;
		}
		SetBlocking(fd, true);
		timeval tv{};
		tv.tv_sec = io_ms / 1000;
		tv.tv_usec = (io_ms % 1000) * 1000;
		setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
		setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
		return fd;
	}

	bool Random(void* buf, size_t len)
	{
		unsigned char* p = static_cast<unsigned char*>(buf);
#ifndef NET_HOST
		/* the kernel's arc4random, up to 256 bytes a call */
		size_t left = len;
		unsigned char* at = p;
		while (left > 0)
		{
			int mib[2] = {CTL_KERN, KERN_ARND};
			size_t got = left > 256 ? 256 : left;
			if (sysctl(mib, 2, at, &got, nullptr, 0) != 0 || got == 0)
				break;
			at += got;
			left -= got;
		}
		if (left == 0)
			return true;
#endif
		const int fd = open("/dev/urandom", O_RDONLY);
		if (fd < 0)
			return false;
		while (len > 0)
		{
			const ssize_t n = read(fd, p, len);
			if (n <= 0)
				break;
			p += n;
			len -= static_cast<size_t>(n);
		}
		close(fd);
		return len == 0;
	}

	bool Ready(std::string& error)
	{
		std::lock_guard<std::mutex> lock(g_once);
		if (g_ready)
			return true;
		fe::HttpsPlatform platform;
		platform.connect = [](const std::string& h, uint16_t port, int t, int io, std::string& e) {
			return Connect(h, port, t, io, e);
		};
		platform.random = [](void* b, size_t n) { return Random(b, n); };
		platform.log = [](const std::string& s) {
			if (g_log)
				g_log("https: %s", s.c_str());
		};
		g_client.reset(new fe::HttpsClient(std::move(platform)));
		g_client->user_agent = "Furry5ZX/1.0";
		g_client->connect_timeout_ms = 8000;
		g_client->io_timeout_ms = 12000;
		if (!g_client->Init(error))
			return false;
		if (!g_test_root.empty() && !g_client->AddRoots(g_test_root.c_str(), error))
			return false;
		g_ready = true;
		return true;
	}
} // namespace

extern "C" void net_start(void (*log)(char const *fmt, ...)) { g_log = log; }

extern "C" bool net_add_test_root(char const *pem)
{
	g_test_root = pem;
	return true;
}

extern "C" void net_abort(void)
{
	if (g_ready)
		g_client->Abort();
}

extern "C" int net_get(char const *url, size_t max, uint8_t **data, size_t *len, volatile size_t *received, char *error,
	size_t error_cap)
{
	*data = nullptr;
	*len = 0;
	std::string why;
	if (!Ready(why))
	{
		snprintf(error, error_cap, "secure connections are not available: %s", why.c_str());
		return -1;
	}
	uint8_t* body = nullptr;
	size_t have = 0, room = 0;
	bool too_big = false;
	const int status = g_client->Get(
		url, false, 0, 0,
		[&](const void* p, size_t n) {
			if (have + n > max)
			{
				too_big = true;
				return false;
			}
			if (have + n > room)
			{
				room = (have + n) * 2 < max ? (have + n) * 2 : max;
				uint8_t* grown = static_cast<uint8_t*>(realloc(body, room));
				if (!grown)
					return false;
				body = grown;
			}
			memcpy(body + have, p, n);
			have += n;
			if (received)
				*received = have;
			return true;
		},
		90000, &why);
	if (status == 200 && !too_big && have > 0)
	{
		*data = body;
		*len = have;
		error[0] = 0;
		return 200;
	}
	free(body);
	if (too_big)
		snprintf(error, error_cap, "the file is too large");
	else if (status < 0)
		snprintf(error, error_cap, "%s", why.empty() ? "the connection failed" : why.c_str());
	else if (status == 200)
		snprintf(error, error_cap, "the server sent nothing");
	else
		snprintf(error, error_cap, "the server answered %d", status);
	return status == 200 ? -2 : status;
}
