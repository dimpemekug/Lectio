/* CPU at full clock while keys come in (cpuboost.c). The ondemand governor
 * clocks the CPU down during a pause and does not ramp up in time for the
 * ~100 ms of work after a key (OTTIMIZZAZIONI.md, second measurement), so
 * a key raises the policy's minimum to its maximum and CPU_BOOST_MS
 * without keys puts the minimum back. No clock and no logging here: the
 * caller passes the time and the cpufreq folder (a test folder in tests). */
#ifndef CPUBOOST_H
#define CPUBOOST_H

struct cpuboost {
	char dir[160];                             /* cpufreq folder; "" = cannot boost */
	char min[24], max[24];                     /* the policy's own limits, as read at start */
	char governor[24];
	int on;                                    /* the minimum is at the maximum now */
	long last_key;
};

/* Reads scaling_min_freq, scaling_max_freq and scaling_governor in dir.
 * 0 if boosting can work (both limits read and different); -1 otherwise,
 * and the other calls do nothing. */
int cpuboost_init(struct cpuboost *b, const char *dir);

/* A key at now: full clock. 1 if this switched the boost on. */
int cpuboost_key(struct cpuboost *b, long now);

/* No key at now: after idle_ms since the last key the minimum goes back.
 * 1 if this switched the boost off. */
int cpuboost_idle(struct cpuboost *b, long now, long idle_ms);

/* The minimum back to its own value at once (before suspend or exit). */
void cpuboost_off(struct cpuboost *b);

/* After a suspend: the i.MX50 kernel (arch/arm/mach-mx5/pm.c) drops the
 * clock to 160 MHz on suspend but tells cpufreq it went to 800, and does
 * not put the old clock back on resume. cpufreq then believes it runs at
 * the maximum, so neither ondemand nor a raised minimum ask for more.
 * Lowering the maximum to the minimum and back makes the driver set a real
 * clock again; the governor is written back too. The boost is left off. */
void cpuboost_resync(struct cpuboost *b);

#endif
