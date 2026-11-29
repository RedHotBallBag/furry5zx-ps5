#pragma once
#include <stdbool.h>
#include <stdint.h>

bool net_console_resolve(char const *host, uint32_t *ip_be);
bool net_console_nonblock(int fd);
