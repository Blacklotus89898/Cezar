#include "strs.h"

#include <stdio.h>

void *my_memmove(void *dst, const void *src, size_t n)
{
    return dst; /* TODO */
}

size_t my_strlcpy(char *dst, const char *src, size_t size)
{
    return 0; /* TODO */
}

int parse_u32(const char *s, uint32_t *out)
{
    return -1; /* TODO */
}

int parse_ipv4(const char *s, uint32_t *out)
{
    return -1; /* TODO */
}

char *format_ipv4(uint32_t addr, char *buf)
{
    buf[0] = '\0'; /* TODO */
    return buf;
}
