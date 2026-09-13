/*
 * ex03_ringbuf — a byte ring buffer over caller-provided storage.
 *
 * This is THE embedded data structure: UART RX buffers, NIC descriptor rings,
 * kfifo in the Linux kernel, log buffers. Design (same as kfifo):
 *
 *   - capacity is a power of two, so `index & (cap - 1)` replaces `index % cap`
 *   - `head` and `tail` are free-running counters that are NEVER wrapped;
 *     used = head - tail (unsigned subtraction wraps correctly), so the buffer
 *     can be completely full without the "waste one slot" trick
 *   - no malloc: the caller owns the storage (static array, DMA region, ...)
 *
 * Writes copy in at most two memcpy's (the part up to the end, then the wrap).
 */
#ifndef EX03_RINGBUF_H
#define EX03_RINGBUF_H

#include <stddef.h>
#include <stdint.h>

struct ringbuf {
    uint8_t *buf;
    size_t cap;   /* power of two */
    size_t head;  /* total bytes ever written */
    size_t tail;  /* total bytes ever read */
};

/* Returns 0, or -1 if cap is not a nonzero power of two. */
int rb_init(struct ringbuf *rb, uint8_t *storage, size_t cap);

size_t rb_used(const struct ringbuf *rb);
size_t rb_avail(const struct ringbuf *rb);

/* Copy up to len bytes in. Returns the number of bytes actually written
 * (short write when full — never overwrite unread data). */
size_t rb_write(struct ringbuf *rb, const uint8_t *data, size_t len);

/* Copy up to len bytes out and consume them. Returns bytes read. */
size_t rb_read(struct ringbuf *rb, uint8_t *out, size_t len);

/* Like rb_read but does not consume. */
size_t rb_peek(const struct ringbuf *rb, uint8_t *out, size_t len);

/* Discard up to len bytes. Returns bytes discarded. */
size_t rb_skip(struct ringbuf *rb, size_t len);

#endif
