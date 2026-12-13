/* Suspend diagnostics; see suspend.h. */
#include <stdio.h>
#include <string.h>
#include "settings.h"
#include "suspend.h"

const char *suspend_state(int mode)
{
	switch (mode) {
	case SLEEP_MEM:     return "mem";
	default:            return NULL;
	}
}

int suspend_mark_format(char *out, int n, const char *state, long when)
{
	int k = snprintf(out, n, "%s %ld\n", state, when);

	return k < 0 || k >= n ? -1 : 0;
}

int suspend_mark_parse(const char *text, char *state, int n, long *when)
{
	char word[16];

	if (!text || n < 1 || sscanf(text, "%15s %ld", word, when) != 2 || strlen(word) >= (size_t)n)
		return -1;
	if (strcmp(word, "mem") && strcmp(word, "standby"))   /* standby: from an older version */
		return -1;
	strcpy(state, word);
	return 0;
}

const char *klog_last_suspend(const char *buf, int len)
{
	static const char key[] = "PM: Syncing filesystems";
	const int k = sizeof key - 1;
	int i;

	if (!buf)
		return NULL;
	for (i = len - k; i >= 0; i--)
		if (!memcmp(buf + i, key, k)) {
			while (i > 0 && buf[i - 1] != '\n')
				i--;
			return buf + i;
		}
	return NULL;
}
