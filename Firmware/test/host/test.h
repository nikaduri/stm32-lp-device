/**
 * @file    test.h
 * @brief   Minimal host unit-test framework (no dependencies).
 *
 * Write a test anywhere under test/host/test_*.c:
 *
 *   #include "test.h"
 *   #include "datetime.h"
 *
 *   TEST(datetime_leap_years)
 *   {
 *     CHECK(dt_is_leap(2028));
 *     CHECK_EQ_INT(29, dt_days_in_month(2028, 2));
 *   }
 *
 * Tests register themselves (constructor attribute) and test_main.c runs
 * them all: `make test`, or `make test FILTER=datetime` for a subset. A
 * failed CHECK reports the file and line and the test continues; the run
 * exits non-zero if anything failed.
 */
#ifndef TEST_H
#define TEST_H

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

typedef void (*test_fn)(void);

void test_register(const char *name, test_fn fn);
void test_fail(const char *file, int line, const char *msg);
void test_fail_int(const char *file, int line, const char *expr, long long expected, long long actual);
void test_fail_str(const char *file, int line, const char *expr, const char *expected, const char *actual);

#define TEST(name)                                                          \
  static void test_##name(void);                                            \
  __attribute__((constructor)) static void test_reg_##name(void)           \
  { test_register(#name, test_##name); }                                    \
  static void test_##name(void)

#define CHECK(cond) \
  do { if (!(cond)) { test_fail(__FILE__, __LINE__, #cond); } } while (0)

#define CHECK_EQ_INT(expected, actual)                                      \
  do { long long e_ = (long long)(expected), a_ = (long long)(actual);      \
       if (e_ != a_) { test_fail_int(__FILE__, __LINE__, #actual, e_, a_); } } while (0)

#define CHECK_EQ_STR(expected, actual)                                      \
  do { const char *e_ = (expected), *a_ = (actual);                         \
       if ((e_ == NULL) || (a_ == NULL) || (strcmp(e_, a_) != 0))           \
       { test_fail_str(__FILE__, __LINE__, #actual, e_, a_); } } while (0)

/* Stops the current test after a failed precondition. */
#define REQUIRE(cond) \
  do { if (!(cond)) { test_fail(__FILE__, __LINE__, #cond); return; } } while (0)

/* Writes a 128x64 frame buffer (SSD1306 page layout) as a PBM image, for
 * eyeballing UI and frog frames: test_dump_pbm("build/test/home.pbm", buf). */
void test_dump_pbm(const char *path, const uint8_t *fb);

#endif /* TEST_H */
