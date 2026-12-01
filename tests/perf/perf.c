/* See perf.h. */
#include <time.h>
#include "perf.h"

long perf_now_us(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000000L + t.tv_nsec / 1000;
}

void perf_report(const char *what, double ms, double budget_ms)
{
	printf("    %-46s %8.3f ms  (limite %g ms)\n", what, ms, budget_ms);
	CHECK(ms <= budget_ms);
}
