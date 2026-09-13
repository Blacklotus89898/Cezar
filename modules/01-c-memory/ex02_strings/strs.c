#include "strs.h"

#include <stdio.h>

void *my_memmove(void *dst, const void *src, size_t n)
{
    unsigned char *d = dst;
    const unsigned char *s = src;
    if (d == s || n == 0)
        return dst;
    /* Comparing unrelated pointers with < is technically unspecified in ISO C;
     * converting to uintptr_t is the portable-enough idiom libc effectively uses. */
    if ((uintptr_t)d < (uintptr_t)s) {
        for (size_t i = 0; i < n; i++)      /* forward: dst is before src */
            d[i] = s[i];
    } else {
        for (size_t i = n; i-- > 0;)        /* backward: dst overlaps src's tail */
            d[i] = s[i];
    }
    return dst;
}

size_t my_strlcpy(char *dst, const char *src, size_t size)
{
    size_t len = 0;
    while (src[len])
        len++;
    if (size > 0) {
        size_t n = len < size - 1 ? len : size - 1;
        for (size_t i = 0; i < n; i++)
            dst[i] = src[i];
        dst[n] = '\0';
    }
    return len;
}

int parse_u32(const char *s, uint32_t *out)
{
    if (!s || !*s)
        return -1;
    uint64_t v = 0;
    for (; *s; s++) {
        if (*s < '0' || *s > '9')
            return -1;
        v = v * 10 + (uint64_t)(*s - '0');
        if (v > UINT32_MAX)
            return -1; /* check each step so a long digit string can't wrap uint64 */
    }
    *out = (uint32_t)v;
    return 0;
}

int parse_ipv4(const char *s, uint32_t *out)
{
    if (!s)
        return -1;
    uint32_t addr = 0;
    for (int octet = 0; octet < 4; octet++) {
        if (octet > 0) {
            if (*s != '.')
                return -1;
            s++;
        }
        int digits = 0;
        unsigned val = 0;
        const char *start = s;
        while (*s >= '0' && *s <= '9') {
            val = val * 10 + (unsigned)(*s - '0');
            s++;
            if (++digits > 3)
                return -1;
        }
        if (digits == 0 || val > 255)
            return -1;
        if (digits > 1 && start[0] == '0')
            return -1; /* "01" is ambiguous (octal in inet_aton!) — reject */
        addr = (addr << 8) | val;
    }
    if (*s != '\0')
        return -1;
    *out = addr;
    return 0;
}

char *format_ipv4(uint32_t addr, char *buf)
{
    snprintf(buf, 16, "%u.%u.%u.%u", (unsigned)(addr >> 24) & 0xFF, (unsigned)(addr >> 16) & 0xFF,
             (unsigned)(addr >> 8) & 0xFF, (unsigned)addr & 0xFF);
    return buf;
}
