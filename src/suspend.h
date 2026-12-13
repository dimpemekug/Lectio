/* Suspend diagnostics (suspend.c). Deep sleep once hung the Kindle 4 on
 * resume, without a trace: these pieces let the log say where.
 *   - Before writing to /sys/power/state, a marker file is written and
 *     synced; it goes away after the resume. A marker found at start means
 *     the last suspend never came back (and how long until the restart:
 *     ~2 min is the i.MX50 watchdog, longer is a reset by hand).
 *   - After the resume, the kernel's messages from that suspend on are
 *     saved next to the log.
 * No files, clock or kernel calls here: tests/unit/suspend_test.c. */
#ifndef SUSPEND_H
#define SUSPEND_H

/* The word for /sys/power/state for an enum sleep_mode; NULL: no suspend. */
const char *suspend_state(int mode);

/* The marker's text: "<state> <time>\n". -1 if n is too small. */
int suspend_mark_format(char *out, int n, const char *state, long when);

/* Reads a marker back. 0 and *state, *when if it is one; -1 otherwise. */
int suspend_mark_parse(const char *text, char *state, int n, long *when);

/* In a kernel log of len bytes, the start of the line of the last suspend
 * ("PM: Syncing filesystems", written by the kernel before it freezes
 * the tasks); NULL if there is none. */
const char *klog_last_suspend(const char *buf, int len);

#endif
