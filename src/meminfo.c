/* See meminfo.h. Kernel 2.6.31 (the Kindle's) has no MemAvailable: what is
 * free plus the page cache and buffers is what MuPDF could still get. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "meminfo.h"

/* The number after "key:" in text, in kB; -1 if it is not there. */
static long field(const char *text, const char *key)
{
	size_t n = strlen(key);
	const char *p = text;

	while (p && (p = strstr(p, key))) {
		if ((p == text || p[-1] == '\n') && p[n] == ':')
			return strtol(p + n + 1, NULL, 10);
		p += n;
	}
	return -1;
}

int mem_parse(const char *meminfo, const char *status, struct mem *m)
{
	m->total_kb = meminfo ? field(meminfo, "MemTotal") : -1;
	m->free_kb = meminfo ? field(meminfo, "MemFree") : -1;
	m->buffers_kb = meminfo ? field(meminfo, "Buffers") : -1;
	m->cached_kb = meminfo ? field(meminfo, "Cached") : -1;
	m->available_kb = meminfo ? field(meminfo, "MemAvailable") : -1;
	if (m->available_kb < 0 && m->free_kb >= 0)
		m->available_kb = m->free_kb + (m->buffers_kb > 0 ? m->buffers_kb : 0) +
		                  (m->cached_kb > 0 ? m->cached_kb : 0);
	m->rss_kb = status ? field(status, "VmRSS") : -1;
	m->peak_kb = status ? field(status, "VmHWM") : -1;
	return m->total_kb > 0 && m->free_kb >= 0 ? 0 : -1;
}

void mem_format(const struct mem *m, const char *when, char *out, int n)
{
	snprintf(out, n, "mem %s: available %ld MB of %ld (free %ld, cache %ld), lectio %ld MB, peak %ld MB",
	         when, m->available_kb / 1024, m->total_kb / 1024, m->free_kb / 1024,
	         (m->cached_kb > 0 ? m->cached_kb : 0) / 1024 + (m->buffers_kb > 0 ? m->buffers_kb : 0) / 1024,
	         m->rss_kb < 0 ? -1 : m->rss_kb / 1024, m->peak_kb < 0 ? -1 : m->peak_kb / 1024);
}
