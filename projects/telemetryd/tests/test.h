/*
 * test.h — a tiny, dependency-free unit test harness usable from C11 and C++17.
 *
 *   #include "test.h"
 *   TEST(adds_numbers) { CHECK_EQ(add(2, 2), 4); }
 *
 * Include it from exactly ONE translation unit per test binary (it defines main).
 * Run a subset:   ./run_tests <substring>
 *
 * CHECK* macros `return` from the enclosing function on failure, so use them in
 * the TEST body (not inside worker threads — collect results and check after join).
 */
#ifndef CRASH_TEST_H
#define CRASH_TEST_H

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
#include <exception>
#endif

typedef void (*t_fn_)(void);
struct t_case_ { const char *name; t_fn_ fn; };

static struct t_case_ t_cases_[512];
static int t_ncases_;
static int t_failed_now_;

static void t_register_(const char *name, t_fn_ fn)
{
    if (t_ncases_ < (int)(sizeof t_cases_ / sizeof t_cases_[0])) {
        t_cases_[t_ncases_].name = name;
        t_cases_[t_ncases_].fn = fn;
        t_ncases_++;
    }
}

#define TEST(name)                                                              \
    static void test_##name(void);                                              \
    __attribute__((constructor)) static void t_reg_##name(void)                 \
    { t_register_(#name, test_##name); }                                        \
    static void test_##name(void)

#define T_FAIL_(...)                                                            \
    do {                                                                        \
        fprintf(stderr, "    %s:%d: ", __FILE__, __LINE__);                     \
        fprintf(stderr, __VA_ARGS__);                                           \
        fputc('\n', stderr);                                                    \
        t_failed_now_ = 1;                                                      \
        return;                                                                 \
    } while (0)

#define CHECK(cond)                                                             \
    do { if (!(cond)) T_FAIL_("CHECK(%s) failed", #cond); } while (0)

/* Integer / pointer equality. Evaluates each argument once. */
#define CHECK_EQ(a, b)                                                          \
    do {                                                                        \
        long long t_a_ = (long long)(a), t_b_ = (long long)(b);                 \
        if (t_a_ != t_b_)                                                       \
            T_FAIL_("CHECK_EQ(%s, %s): %lld != %lld  (0x%llx vs 0x%llx)",       \
                    #a, #b, t_a_, t_b_,                                         \
                    (unsigned long long)t_a_, (unsigned long long)t_b_);        \
    } while (0)

#define CHECK_NE(a, b)                                                          \
    do {                                                                        \
        long long t_a_ = (long long)(a), t_b_ = (long long)(b);                 \
        if (t_a_ == t_b_)                                                       \
            T_FAIL_("CHECK_NE(%s, %s): both are %lld", #a, #b, t_a_);           \
    } while (0)

#define CHECK_STREQ(a, b)                                                       \
    do {                                                                        \
        const char *t_a_ = (a), *t_b_ = (b);                                    \
        if (!t_a_ || !t_b_ || strcmp(t_a_, t_b_) != 0)                          \
            T_FAIL_("CHECK_STREQ(%s, %s): \"%s\" != \"%s\"", #a, #b,            \
                    t_a_ ? t_a_ : "(null)", t_b_ ? t_b_ : "(null)");            \
    } while (0)

#define CHECK_MEMEQ(a, b, n)                                                    \
    do {                                                                        \
        if (memcmp((a), (b), (n)) != 0)                                         \
            T_FAIL_("CHECK_MEMEQ(%s, %s, %s): buffers differ", #a, #b, #n);     \
    } while (0)

int main(int argc, char **argv)
{
    const char *filter = argc > 1 ? argv[1] : NULL;
    int ran = 0, failed = 0;
    setvbuf(stdout, NULL, _IONBF, 0);
    for (int i = 0; i < t_ncases_; i++) {
        if (filter && !strstr(t_cases_[i].name, filter))
            continue;
        ran++;
        t_failed_now_ = 0;
        printf("[ RUN  ] %s\n", t_cases_[i].name);
#ifdef __cplusplus
        try {
            t_cases_[i].fn();
        } catch (const std::exception &e) {
            fprintf(stderr, "    uncaught exception: %s\n", e.what());
            t_failed_now_ = 1;
        } catch (...) {
            fprintf(stderr, "    uncaught non-std exception\n");
            t_failed_now_ = 1;
        }
#else
        t_cases_[i].fn();
#endif
        printf(t_failed_now_ ? "[ FAIL ] %s\n" : "[  OK  ] %s\n", t_cases_[i].name);
        failed += t_failed_now_;
    }
    printf("\n%d/%d tests passed\n", ran - failed, ran);
    return failed ? 1 : 0;
}

#endif /* CRASH_TEST_H */
