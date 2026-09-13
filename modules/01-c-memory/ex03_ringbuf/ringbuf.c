#include "ringbuf.h"

#include <string.h>

int rb_init(struct ringbuf *rb, uint8_t *storage, size_t cap)
{
    return -1; /* TODO */
}

size_t rb_used(const struct ringbuf *rb)
{
    return 0; /* TODO */
}

size_t rb_avail(const struct ringbuf *rb)
{
    return 0; /* TODO */
}

size_t rb_write(struct ringbuf *rb, const uint8_t *data, size_t len)
{
    return 0; /* TODO: at most two memcpy calls */
}

size_t rb_peek(const struct ringbuf *rb, uint8_t *out, size_t len)
{
    return 0; /* TODO */
}

size_t rb_read(struct ringbuf *rb, uint8_t *out, size_t len)
{
    return 0; /* TODO: peek, then advance */
}

size_t rb_skip(struct ringbuf *rb, size_t len)
{
    return 0; /* TODO */
}
