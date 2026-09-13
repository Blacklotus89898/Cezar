/*
 * bug08_undefined_behavior — output differs between debug and release builds.
 *
 *   make lab && ./build/debug/lab/bug08_undefined_behavior
 *   make MODE=release lab && ./build/release/lab/bug08_undefined_behavior
 *   make MODE=asan lab && ./build/asan/lab/bug08_undefined_behavior   # UBSan is included
 *
 * The compiler is allowed to assume UB never happens and optimise accordingly.
 * Three kinds here: signed overflow, oversized shift, out-of-range array index.
 */
#include <inttypes.h>
#include <stdio.h>

/* Does adding one packet overflow the counter? */
static int will_overflow(int counter)
{
    return counter + 1 < counter; /* at -O2 gcc folds this to 0 */
}

static uint32_t netmask(unsigned len)
{
    return 0xFFFFFFFFu << (32 - len); /* len == 0 → shift by 32 */
}

static const char *dscp_name(unsigned dscp)
{
    static const char *names[] = {"BE", "CS1", "AF11", "CS2", "EF"};
    static const unsigned codes[] = {0, 8, 10, 16, 46};
    for (unsigned i = 0; i <= 5; i++)
        if (codes[i] == dscp)
            return names[i];
    return "?";
}

int main(void)
{
    volatile int max = __INT_MAX__; /* volatile: stop the compiler proving things at compile time */
    volatile unsigned zero = 0;
    printf("will_overflow(INT_MAX) = %d (expected 1)\n", will_overflow(max));
    printf("netmask(0)  = 0x%08" PRIx32 " (expected 0x00000000)\n", netmask(zero));
    printf("netmask(24) = 0x%08" PRIx32 "\n", netmask(24));
    printf("dscp 34 = %s (expected ?)\n", dscp_name(34));
    return 0;
}
