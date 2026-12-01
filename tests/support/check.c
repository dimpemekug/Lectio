/* See check.h. */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "check.h"

static const char *current;
static int cases, failed_cases, checks, failed_here;

static void fail_header(void)
{
	if (!failed_here++)
		printf("  ✗ %s\n", current ? current : "(fuori da un caso)");
}

int check_true(int ok, const char *expr, const char *file, int line)
{
	checks++;
	if (!ok) {
		fail_header();
		printf("      %s:%d: %s\n", file, line, expr);
	}
	return ok;
}

int check_eq_int(long a, long b, const char *expr, const char *file, int line)
{
	checks++;
	if (a != b) {
		fail_header();
		printf("      %s:%d: %s  (%ld != %ld)\n", file, line, expr, a, b);
	}
	return a == b;
}

int check_eq_str(const char *a, const char *b, const char *expr, const char *file, int line)
{
	int ok = a && b && !strcmp(a, b);

	checks++;
	if (!ok) {
		fail_header();
		printf("      %s:%d: %s  (\"%s\" != \"%s\")\n", file, line, expr, a ? a : "(null)", b ? b : "(null)");
	}
	return ok;
}

void test_run(const char *name, void (*fn)(void))
{
	current = name;
	failed_here = 0;
	cases++;
	fn();
	if (failed_here)
		failed_cases++;
	else
		printf("  ✓ %s\n", name);
	current = NULL;
}

int test_summary(const char *suite)
{
	printf("%s: %d casi, %d controlli, %d casi falliti\n", suite, cases, checks, failed_cases);
	return failed_cases ? 1 : 0;
}

long test_now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000L + t.tv_nsec / 1000000;
}
