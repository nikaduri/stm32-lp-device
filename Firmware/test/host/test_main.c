/**
 * @file    test_main.c
 * @brief   Runner for the host unit tests. See test.h.
 */
#include "test.h"
#include <stdlib.h>

#define MAX_TESTS 1024

static struct { const char *name; test_fn fn; } s_tests[MAX_TESTS];
static int s_count;
static int s_failures;
static int s_current_failed;
static const char *s_current;

void test_register(const char *name, test_fn fn)
{
  if (s_count < MAX_TESTS) { s_tests[s_count].name = name; s_tests[s_count].fn = fn; s_count++; }
}

static void mark_failed(void)
{
  if (!s_current_failed) { s_current_failed = 1; }
  s_failures++;
}

void test_fail(const char *file, int line, const char *msg)
{
  mark_failed();
  printf("  FAIL %s:%d: %s (in %s)\n", file, line, msg, s_current);
}

void test_fail_int(const char *file, int line, const char *expr, long long e, long long a)
{
  mark_failed();
  printf("  FAIL %s:%d: %s: expected %lld, got %lld (in %s)\n", file, line, expr, e, a, s_current);
}

void test_fail_str(const char *file, int line, const char *expr, const char *e, const char *a)
{
  mark_failed();
  printf("  FAIL %s:%d: %s: expected \"%s\", got \"%s\" (in %s)\n", file, line, expr,
         e ? e : "(null)", a ? a : "(null)", s_current);
}

void test_dump_pbm(const char *path, const uint8_t *fb)
{
  FILE *f = fopen(path, "wb");
  if (f == NULL) { return; }
  fprintf(f, "P1\n128 64\n");
  for (int y = 0; y < 64; y++)
  {
    for (int x = 0; x < 128; x++) { fputc((fb[x + (y / 8) * 128] >> (y & 7)) & 1 ? '1' : '0', f); }
    fputc('\n', f);
  }
  fclose(f);
}

int main(int argc, char **argv)
{
  const char *filter = (argc > 1) ? argv[1] : NULL;
  int run = 0, failed_tests = 0;

  for (int i = 0; i < s_count; i++)
  {
    if ((filter != NULL) && (filter[0] != '\0') && (strstr(s_tests[i].name, filter) == NULL)) { continue; }
    s_current = s_tests[i].name;
    s_current_failed = 0;
    s_tests[i].fn();
    run++;
    if (s_current_failed) { failed_tests++; printf("FAIL %s\n", s_current); }
  }
  printf("\n%d tests, %d failed, %d failed checks\n", run, failed_tests, s_failures);
  return (failed_tests == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
