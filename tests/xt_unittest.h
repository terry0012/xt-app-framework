/**
 * @file xt_unittest.h
 *
 * Minimal Unity-style test harness for `frameworks/` tests.
 *
 * The repository's full Unity (`third_party/lvgl/tests/unity`) links LVGL,
 * while the framework layer must stay tool-kit independent — its tests must
 * build and run without LVGL too. This header keeps the same authoring style
 * (setUp/tearDown, `test_<behavior>(void)`, TEST_ASSERT_*, UNITY_BEGIN /
 * RUN_TEST / UNITY_END) but depends on nothing beyond the C library.
 *
 * Usage (one behavior per TEST, matching the LVGL test convention):
 *
 *   #include "xt_unittest.h"
 *   void setUp(void) { ... reset module under test ... }
 *   void tearDown(void) { ... }
 *   void test_something(void) { TEST_ASSERT_EQUAL_INT(3, 1 + 2); }
 *   int main(void) { UNITY_BEGIN(); RUN_TEST(test_something); return UNITY_END(); }
 *
 * A failing assertion aborts only its own test (longjmp) so the remaining
 * tests still run.
 */

#ifndef XT_UNITTEST_H
#define XT_UNITTEST_H

#include <setjmp.h>
#include <stdio.h>
#include <string.h>

/* Defined by each test translation unit. */
void setUp(void);
void tearDown(void);

static int xt_ut_run;
static int xt_ut_fail;
static jmp_buf xt_ut_jmp;
static const char * xt_ut_cur;

#define XT_UT_FAIL(msg)                                                        \
    do {                                                                       \
        printf("  [FAIL] %s: %s  (%s:%d)\n", xt_ut_cur, (msg), __FILE__, __LINE__); \
        xt_ut_fail++;                                                          \
        longjmp(xt_ut_jmp, 1);                                                 \
    } while(0)

#define TEST_ASSERT_TRUE(cond)                                                 \
    do { if(!(cond)) XT_UT_FAIL("expected true: " #cond); } while(0)

#define TEST_ASSERT_FALSE(cond)                                                \
    do { if((cond)) XT_UT_FAIL("expected false: " #cond); } while(0)

#define TEST_ASSERT_TRUE_MESSAGE(cond, msg)                                    \
    do { if(!(cond)) XT_UT_FAIL(msg); } while(0)

#define TEST_ASSERT_NOT_NULL(ptr)  TEST_ASSERT_TRUE((ptr) != NULL)
#define TEST_ASSERT_NULL(ptr)      TEST_ASSERT_TRUE((ptr) == NULL)

#define TEST_ASSERT_EQUAL_INT(expected, actual)                                \
    do {                                                                       \
        long xt_ut_e = (long)(expected), xt_ut_a = (long)(actual);             \
        if(xt_ut_e != xt_ut_a) {                                               \
            char xt_ut_b[128];                                                 \
            snprintf(xt_ut_b, sizeof(xt_ut_b),                                 \
                     "expected %ld, got %ld: " #actual, xt_ut_e, xt_ut_a);     \
            XT_UT_FAIL(xt_ut_b);                                               \
        }                                                                      \
    } while(0)

#define TEST_ASSERT_EQUAL_STRING(expected, actual)                             \
    do {                                                                       \
        const char * xt_ut_e = (expected), * xt_ut_a = (actual);               \
        if(!xt_ut_e || !xt_ut_a || strcmp(xt_ut_e, xt_ut_a) != 0) {            \
            char xt_ut_b[220];                                                 \
            snprintf(xt_ut_b, sizeof(xt_ut_b), "expected '%s', got '%s'",      \
                     xt_ut_e ? xt_ut_e : "(null)", xt_ut_a ? xt_ut_a : "(null)"); \
            XT_UT_FAIL(xt_ut_b);                                               \
        }                                                                      \
    } while(0)

#define UNITY_BEGIN()   do { xt_ut_run = 0; xt_ut_fail = 0; } while(0)

#define RUN_TEST(fn)                                                           \
    do {                                                                       \
        xt_ut_run++;                                                           \
        xt_ut_cur = #fn;                                                       \
        printf("[ RUN      ] %s\n", #fn);                                      \
        if(setjmp(xt_ut_jmp) == 0) {                                           \
            setUp();                                                           \
            fn();                                                              \
            tearDown();                                                        \
            printf("[       OK ] %s\n", #fn);                                  \
        } else {                                                               \
            tearDown();                                                        \
        }                                                                      \
    } while(0)

#define UNITY_END()                                                            \
    (printf("=== %d run, %d failed ===\n", xt_ut_run, xt_ut_fail),             \
     xt_ut_fail ? 1 : 0)

#endif /*XT_UNITTEST_H*/