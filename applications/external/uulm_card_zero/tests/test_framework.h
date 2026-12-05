#pragma once

/* Minimal host-side test harness: no dependencies beyond the C standard library. */

#include <stdio.h>
#include <string.h>

extern int test_failures;

#define TEST_FAIL(...)                                    \
    do {                                                  \
        fprintf(stderr, "  %s:%d: ", __FILE__, __LINE__); \
        fprintf(stderr, __VA_ARGS__);                     \
        fprintf(stderr, "\n");                            \
        test_failures++;                                  \
        return;                                           \
    } while(0)

#define ASSERT_TRUE(cond)                            \
    do {                                             \
        if(!(cond)) TEST_FAIL("expected %s", #cond); \
    } while(0)

#define ASSERT_EQ_INT(expected, actual)                                         \
    do {                                                                        \
        long long _e = (long long)(expected), _a = (long long)(actual);         \
        if(_e != _a) TEST_FAIL("%s: expected %lld, got %lld", #actual, _e, _a); \
    } while(0)

#define ASSERT_EQ_STR(expected, actual)                                                        \
    do {                                                                                       \
        const char *_e = (expected), *_a = (actual);                                           \
        if(strcmp(_e, _a) != 0) TEST_FAIL("%s: expected \"%s\", got \"%s\"", #actual, _e, _a); \
    } while(0)

#define ASSERT_EQ_MEM(expected, actual, size)                          \
    do {                                                               \
        if(memcmp((expected), (actual), (size)) != 0)                  \
            TEST_FAIL("%s: bytes differ from %s", #actual, #expected); \
    } while(0)

#define RUN_TEST(test)                                                        \
    do {                                                                      \
        int _before = test_failures;                                          \
        test();                                                               \
        printf("%s %s\n", test_failures == _before ? "PASS" : "FAIL", #test); \
    } while(0)
