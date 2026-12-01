/* Timing for the performance tests: run a body many times, print the average
 * and fail when it is over a budget. Budgets are for the PC that runs the
 * tests and are loose (several times the usual time): they catch a hot path
 * that became much slower, not small changes. The Kindle's Cortex-A8 is
 * roughly 10-20 times slower than a recent Mac; tests/README.md says how to
 * time the same paths on the device. */
#ifndef PERF_H
#define PERF_H
#include <stdio.h>
#include "../support/check.h"

/* Average ms of one run of body over n runs (after one warm-up run). */
#define MEASURE(avg_ms, n, body) do {                                     \
		long t0_;                                                         \
		int i_;                                                           \
		body;                                                             \
		t0_ = perf_now_us();                                              \
		for (i_ = 0; i_ < (n); i_++) { body; }                            \
		(avg_ms) = (perf_now_us() - t0_) / 1000.0 / (n);                  \
	} while (0)

long perf_now_us(void);
/* Print "name: 1.234 ms (budget 5 ms)" and check it. */
void perf_report(const char *what, double ms, double budget_ms);

#endif
