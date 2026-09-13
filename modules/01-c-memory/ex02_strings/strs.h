/*
 * ex02_strings — the libc functions that interviewers ask you to rewrite,
 * plus strict input parsing (which is where real-world CVEs live).
 */
#ifndef EX02_STRS_H
#define EX02_STRS_H

#include <stddef.h>
#include <stdint.h>

/* Copy n bytes from src to dst; regions MAY overlap. Returns dst.
 * Do not call memmove/memcpy. Think about which direction to copy. */
void *my_memmove(void *dst, const void *src, size_t n);

/* BSD strlcpy: copy at most size-1 bytes, ALWAYS NUL-terminate if size > 0.
 * Returns strlen(src) so the caller can detect truncation (ret >= size). */
size_t my_strlcpy(char *dst, const char *src, size_t size);

/* Parse a decimal uint32. Whole string must be digits; no sign, no spaces,
 * no empty string, reject overflow (> 4294967295). Returns 0 on success, -1 on error. */
int parse_u32(const char *s, uint32_t *out);

/* Parse dotted-quad IPv4 ("10.0.0.1") into a HOST-byte-order uint32 (0x0A000001).
 * Strict: exactly 4 octets, each 0..255, 1..3 digits, no leading zeros except "0"
 * itself, nothing trailing. Returns 0 on success, -1 on error. */
int parse_ipv4(const char *s, uint32_t *out);

/* Format host-order addr as dotted quad into buf (needs >= 16 bytes). Returns buf. */
char *format_ipv4(uint32_t addr, char *buf);

#endif
