#include "ringbuf.h"
#include "test.h"

TEST(init_rejects_non_power_of_two)
{
    uint8_t mem[16];
    struct ringbuf rb;
    CHECK_EQ(rb_init(&rb, mem, 0), -1);
    CHECK_EQ(rb_init(&rb, mem, 12), -1);
    CHECK_EQ(rb_init(&rb, mem, 16), 0);
    CHECK_EQ(rb_used(&rb), 0);
    CHECK_EQ(rb_avail(&rb), 16);
}

TEST(write_then_read)
{
    uint8_t mem[8], out[8];
    struct ringbuf rb;
    CHECK_EQ(rb_init(&rb, mem, 8), 0);
    CHECK_EQ(rb_write(&rb, (const uint8_t *)"abc", 3), 3);
    CHECK_EQ(rb_used(&rb), 3);
    CHECK_EQ(rb_read(&rb, out, 8), 3);
    CHECK_MEMEQ(out, "abc", 3);
    CHECK_EQ(rb_used(&rb), 0);
}

TEST(full_buffer_uses_every_slot)
{
    uint8_t mem[4], out[4];
    struct ringbuf rb;
    rb_init(&rb, mem, 4);
    CHECK_EQ(rb_write(&rb, (const uint8_t *)"wxyz!", 5), 4); /* short write */
    CHECK_EQ(rb_avail(&rb), 0);
    CHECK_EQ(rb_write(&rb, (const uint8_t *)"q", 1), 0);
    CHECK_EQ(rb_read(&rb, out, 4), 4);
    CHECK_MEMEQ(out, "wxyz", 4);
}

TEST(wraparound_preserves_order)
{
    uint8_t mem[8], out[8];
    struct ringbuf rb;
    rb_init(&rb, mem, 8);
    CHECK_EQ(rb_write(&rb, (const uint8_t *)"123456", 6), 6);
    CHECK_EQ(rb_read(&rb, out, 5), 5);             /* tail at 5 */
    CHECK_EQ(rb_write(&rb, (const uint8_t *)"ABCDEFG", 7), 7); /* crosses end */
    CHECK_EQ(rb_used(&rb), 8);
    CHECK_EQ(rb_peek(&rb, out, 8), 8);
    CHECK_MEMEQ(out, "6ABCDEFG", 8);
    CHECK_EQ(rb_used(&rb), 8);                     /* peek didn't consume */
    CHECK_EQ(rb_skip(&rb, 3), 3);
    CHECK_EQ(rb_read(&rb, out, 8), 5);
    CHECK_MEMEQ(out, "CDEFG", 5);
}

TEST(stress_against_reference_model)
{
    enum { CAP = 64 };
    uint8_t mem[CAP], model[4096], tmp[CAP];
    size_t mhead = 0, mtail = 0; /* model: an ever-growing array */
    struct ringbuf rb;
    rb_init(&rb, mem, CAP);
    uint32_t seed = 12345;
    uint8_t next = 0;
    for (int iter = 0; iter < 20000; iter++) {
        seed = seed * 1103515245u + 12345u;
        size_t n = (seed >> 16) % 40;
        if ((seed >> 8) & 1) {
            uint8_t data[40];
            for (size_t i = 0; i < n; i++)
                data[i] = next++;
            size_t w = rb_write(&rb, data, n);
            size_t expect = n < CAP - (mhead - mtail) ? n : CAP - (mhead - mtail);
            CHECK_EQ(w, expect);
            for (size_t i = 0; i < w; i++)
                model[(mhead++) % sizeof model] = data[i];
            next = (uint8_t)(next - (n - w)); /* un-generate unwritten bytes */
        } else {
            size_t r = rb_read(&rb, tmp, n);
            size_t expect = n < mhead - mtail ? n : mhead - mtail;
            CHECK_EQ(r, expect);
            for (size_t i = 0; i < r; i++)
                CHECK_EQ(tmp[i], model[(mtail++) % sizeof model]);
        }
        CHECK_EQ(rb_used(&rb), mhead - mtail);
    }
}
