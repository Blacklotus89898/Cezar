#include "ringbuf.h"

#include <string.h>

int rb_init(struct ringbuf *rb, uint8_t *storage, size_t cap)
{
    if (cap == 0 || (cap & (cap - 1)) != 0)
        return -1;
    rb->buf = storage;
    rb->cap = cap;
    rb->head = rb->tail = 0;
    return 0;
}

size_t rb_used(const struct ringbuf *rb)
{
    return rb->head - rb->tail;
}

size_t rb_avail(const struct ringbuf *rb)
{
    return rb->cap - rb_used(rb);
}

size_t rb_write(struct ringbuf *rb, const uint8_t *data, size_t len)
{
    size_t n = len < rb_avail(rb) ? len : rb_avail(rb);
    size_t off = rb->head & (rb->cap - 1);
    size_t first = n < rb->cap - off ? n : rb->cap - off;
    memcpy(rb->buf + off, data, first);
    memcpy(rb->buf, data + first, n - first);
    rb->head += n;
    return n;
}

size_t rb_peek(const struct ringbuf *rb, uint8_t *out, size_t len)
{
    size_t n = len < rb_used(rb) ? len : rb_used(rb);
    size_t off = rb->tail & (rb->cap - 1);
    size_t first = n < rb->cap - off ? n : rb->cap - off;
    memcpy(out, rb->buf + off, first);
    memcpy(out + first, rb->buf, n - first);
    return n;
}

size_t rb_read(struct ringbuf *rb, uint8_t *out, size_t len)
{
    size_t n = rb_peek(rb, out, len);
    rb->tail += n;
    return n;
}

size_t rb_skip(struct ringbuf *rb, size_t len)
{
    size_t n = len < rb_used(rb) ? len : rb_used(rb);
    rb->tail += n;
    return n;
}
