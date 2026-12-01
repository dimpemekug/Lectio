/* Key input: every /dev/input/event* device, raw evdev key codes, plus the
 * kernel uevent socket for the power button (POWER_UEVENT in config.h). */
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <linux/input.h>
#include <linux/netlink.h>
#include "lectio.h"

#define MAX_DEV 8
/* newer kernel headers name the event's time fields this way */
#ifdef input_event_sec
#define EV_SEC(e)  ((long)(e).input_event_sec)
#define EV_USEC(e) ((long)(e).input_event_usec)
#else
#define EV_SEC(e)  ((long)(e).time.tv_sec)
#define EV_USEC(e) ((long)(e).time.tv_usec)
#endif

long input_time_ms;
static struct pollfd fds[MAX_DEV + 1];
static int nfds;
static int uevent_fd = -1;

/* Kernel uevents (NETLINK_KOBJECT_UEVENT, multicast group 1). */
static void uevent_init(void)
{
	struct sockaddr_nl a;
	int s = socket(AF_NETLINK, SOCK_DGRAM, NETLINK_KOBJECT_UEVENT);

	if (s < 0) {
		logmsg("input: no uevent socket, power key off");
		return;
	}
	memset(&a, 0, sizeof a);
	a.nl_family = AF_NETLINK;
	a.nl_groups = 1;
	if (bind(s, (struct sockaddr *)&a, sizeof a) < 0) {
		close(s);
		logmsg("input: uevent bind failed, power key off");
		return;
	}
	fcntl(s, F_SETFL, O_NONBLOCK);
	uevent_fd = s;
	fds[nfds].fd = s;
	fds[nfds++].events = POLLIN;
	logmsg("input: uevent socket (power key)");
}

int input_init(void)
{
	DIR *d = opendir(INPUT_DIR);
	struct dirent *e;
	char path[300];

	if (d) {
		while ((e = readdir(d)) && nfds < MAX_DEV) {
			if (strncmp(e->d_name, "event", 5))
				continue;
			snprintf(path, sizeof path, "%s/%s", INPUT_DIR, e->d_name);
			if ((fds[nfds].fd = open(path, O_RDONLY | O_NONBLOCK)) >= 0) {
				fds[nfds++].events = POLLIN;
				logmsg("input: %s", path);
			}
		}
		closedir(d);
	}
	uevent_init();
	return nfds ? 0 : -1;
}

/* 1 if a pending uevent is a power button press. Drains the socket. */
static int power_uevent(void)
{
	char buf[1024];
	ssize_t n;
	int hit = 0;

	while ((n = recv(uevent_fd, buf, sizeof buf - 1, 0)) > 0) {
		buf[n] = 0;                        /* the header "ACTION@DEVPATH" comes first */
		if (!strcmp(buf, POWER_UEVENT))
			hit = 1;
	}
	return hit;
}

/* Next key press (or auto-repeat) code, -1 on timeout. */
int input_raw(int timeout_ms)
{
	struct input_event ev;
	int i;

	if (poll(fds, nfds, timeout_ms) <= 0)
		return -1;
	for (i = 0; i < nfds; i++) {
		if (!(fds[i].revents & POLLIN))
			continue;
		if (fds[i].fd == uevent_fd) {
			if (power_uevent()) {
				struct timeval tv;
				gettimeofday(&tv, NULL);       /* the same clock as evdev's times */
				input_time_ms = tv.tv_sec * 1000L + tv.tv_usec / 1000;
				return K_POWER;
			}
			continue;
		}
		while (read(fds[i].fd, &ev, sizeof ev) == sizeof ev)
			if (ev.type == EV_KEY && ev.value != 0) {
				input_time_ms = EV_SEC(ev) * 1000L + EV_USEC(ev) / 1000;   /* pressed, not read */
				return ev.code;
			}
	}
	return -1;
}
