/* Memory figures for the log (meminfo.c), to choose MUPDF_STORE on the
 * device. No MuPDF or files here: the caller passes the texts. */
#ifndef MEMINFO_H
#define MEMINFO_H

struct mem {
	long total_kb, free_kb, cached_kb, buffers_kb;
	long available_kb;                         /* MemAvailable, or free + buffers + cached */
	long rss_kb, peak_kb;                      /* this process: VmRSS, VmHWM; -1 unknown */
};

/* meminfo: /proc/meminfo; status: /proc/self/status (either may be NULL).
 * 0 if meminfo had the totals. */
int mem_parse(const char *meminfo, const char *status, struct mem *m);
void mem_format(const struct mem *m, const char *when, char *out, int n);   /* one log line */

#endif
