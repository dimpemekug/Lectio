/* Memory figures for the log (src/meminfo.c). */
#include <stdio.h>
#include <string.h>
#include "../../src/meminfo.h"
#include "../support/check.h"

/* As the Kindle's 2.6.31 kernel writes it: no MemAvailable. */
static const char *old_kernel =
	"MemTotal:         255152 kB\n"
	"MemFree:          120400 kB\n"
	"Buffers:            8200 kB\n"
	"Cached:            40960 kB\n"
	"SwapCached:        99999 kB\n"
	"Active:            60000 kB\n";

static const char *new_kernel =
	"MemTotal:        1000000 kB\n"
	"MemFree:          100000 kB\n"
	"MemAvailable:     700000 kB\n"
	"Buffers:           10000 kB\n"
	"Cached:           300000 kB\n";

static const char *status =
	"Name:\tlectio\n"
	"VmPeak:\t   99999 kB\n"
	"VmHWM:\t    61440 kB\n"
	"VmRSS:\t    40960 kB\n";

static void kernel_vecchio(void)
{
	struct mem m;

	CHECK(mem_parse(old_kernel, status, &m) == 0);
	CHECK_EQ_INT(m.total_kb, 255152);
	CHECK_EQ_INT(m.cached_kb, 40960);                      /* not SwapCached */
	CHECK_EQ_INT(m.available_kb, 120400 + 8200 + 40960);   /* free + buffers + cache */
	CHECK_EQ_INT(m.rss_kb, 40960);
	CHECK_EQ_INT(m.peak_kb, 61440);
}

static void kernel_nuovo(void)
{
	struct mem m;

	CHECK(mem_parse(new_kernel, NULL, &m) == 0);
	CHECK_EQ_INT(m.available_kb, 700000);                  /* the kernel's own figure */
	CHECK(m.rss_kb == -1 && m.peak_kb == -1);              /* no status: unknown */
}

static void senza_dati(void)
{
	struct mem m;

	CHECK(mem_parse(NULL, status, &m) == -1);
	CHECK(mem_parse("niente di utile\n", NULL, &m) == -1);
}

static void riga_del_log(void)
{
	struct mem m;
	char line[200];

	mem_parse(old_kernel, status, &m);
	mem_format(&m, "book open", line, sizeof line);
	CHECK_EQ_STR(line, "mem book open: available 165 MB of 249 (free 117, cache 48), lectio 40 MB, peak 60 MB");
}

int main(void)
{
	puts("meminfo_test");
	RUN("Sul kernel del Kindle la memoria disponibile è libera più cache", kernel_vecchio);
	RUN("Dove il kernel dà MemAvailable si usa quella", kernel_nuovo);
	RUN("Senza i totali non si scrive nulla", senza_dati);
	RUN("La riga del log dice disponibile, totale, uso e picco di Lectio", riga_del_log);
	return test_summary("meminfo_test");
}
