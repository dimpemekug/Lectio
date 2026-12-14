/* lectio: PID 1 on the Kindle. Mounts the basics, then runs the UI in a
 * child process and respawns it if it ever dies.
 *   lectio        normal start
 *   lectio keys   print raw key codes (also when .lectio/keys exists) */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "lectio.h"
#include "meminfo.h"
#include "cpuboost.h"
#include "suspend.h"
#include "clock.h"
#include "wifi.h"
#include <sys/time.h>
#ifdef __linux__
#include <sys/ioctl.h>
#include <sys/klog.h>
#include <linux/rtc.h>
#endif

#define LOG_FILE STATE_DIR "/log.txt"
#define SUSPEND_MARK  STATE_DIR "/suspend-pending"   /* there while the device is suspended (suspend.h) */
#define SUSPEND_KLOG  STATE_DIR "/suspend-dmesg.txt" /* the kernel's messages of the last suspend */

fz_context *ctx;
uint8_t screen[SCREEN_W * SCREEN_H];

/* The log stays open between lines (opening a file on the FAT for every
 * line is slow). log_close() lets go of it before the drive is unmounted;
 * the next line opens it again. */
static FILE *log_f;

void log_close(void)
{
	if (log_f)
		fclose(log_f);
	log_f = NULL;
}

void logmsg(const char *fmt, ...)
{
	va_list ap;

	if (!log_f && (log_f = fopen(LOG_FILE, "a")))
		fseek(log_f, 0, SEEK_END);
	if (log_f && ftell(log_f) > 256 * 1024) {   /* keep the log small */
		log_close();
		remove(LOG_FILE);
		log_f = fopen(LOG_FILE, "a");
	}
	if (!log_f)
		return;
	fprintf(log_f, "%ld ", (long)time(NULL));
	va_start(ap, fmt);
	vfprintf(log_f, fmt, ap);
	va_end(ap);
	fputc('\n', log_f);
	fflush(log_f);                             /* every line reaches the file at once */
}

/* One "mem" line in the log, to choose MUPDF_STORE from what the device has
 * left while a book is open. Nothing on a system without these files. */
void mem_log(const char *when)
{
	char *meminfo = file_read(MEMINFO_FILE), *status = file_read(PROC_STATUS_FILE), line[200];
	struct mem m;

	if (!mem_parse(meminfo, status, &m)) {
		mem_format(&m, when, line, sizeof line);
		logmsg("%s", line);
	}
	free(meminfo);
	free(status);
}

static long now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000L + ts.tv_nsec / 1000000;
}

long prof_ms(void) { return now_ms(); }

int profile_on;

static long read_long(const char *path)
{
	FILE *f = fopen(path, "r");
	long v = -1;

	if (f) {
		if (fscanf(f, "%ld", &v) != 1)
			v = -1;
		fclose(f);
	}
	return v;
}

/* cpuinfo_cur_freq asks the clock itself; scaling_cur_freq is what the
 * governor last set, which hardware DVFS can change behind its back. */
long cpu_khz(void)
{
	long v;

	if (!CPUFREQ_DIR[0])
		return -1;
	v = read_long(CPUFREQ_DIR "/cpuinfo_cur_freq");
	return v >= 0 ? v : read_long(CPUFREQ_DIR "/scaling_cur_freq");
}

/* With the profile on: the state of the hardware DVFS of the core (its
 * file answers with a sentence) and the CPU clock, after rc.local. */
static void power_diag(void)
{
	char dvfs[64] = "missing";
	FILE *f;

	if (!profile_on || !CPUFREQ_DIR[0])
		return;
	if ((f = fopen(DVFS_CORE_ENABLE, "r"))) {
		if (!fgets(dvfs, sizeof dvfs, f))
			strcpy(dvfs, "unreadable");
		fclose(f);
		dvfs[strcspn(dvfs, "\n")] = 0;
	}
	logmsg("power: dvfs_core \"%s\", cpu %ld kHz (governor's %ld)",
	       dvfs, cpu_khz(), read_long(CPUFREQ_DIR "/scaling_cur_freq"));
}

void profile_check(void)
{
	int on = access(PROFILE_FILE, F_OK) == 0;

	if (on != profile_on)
		logmsg("profile %s", on ? "on" : "off");
	profile_on = on;
	power_diag();
}

long saver_ms;
static long last_key;
static struct cpuboost boost;                  /* full clock while keys come in */                          /* last key press, or end of USB mode */

void settings_load(void)
{
	char buf[1024] = "";
	FILE *f = fopen(SETTINGS_FILE, "r");

	if (f) {
		size_t n = fread(buf, 1, sizeof buf - 1, f);
		buf[n] = 0;
		fclose(f);
	}
	settings_parse(&set, buf);
	gfx_theme = set.theme;
}

void settings_save(void)
{
	char buf[1024];

	if (settings_format(&set, buf, sizeof buf) || file_put(SETTINGS_FILE, buf))
		logmsg("could not save settings");
}

/* Fit an image onto the cleared screen: a file on the drive root, or
 * (name starting with '/' or full) a path of its own. */
static int saver_image(const char *name)
{
	char path[300];
	fz_document *doc = NULL;
	fz_page *page = NULL;
	fz_pixmap *pm = NULL;
	fz_rect r;
	float s;
	int ok = 0;

	if (strchr(name, '/'))
		snprintf(path, sizeof path, "%s", name);
	else
		snprintf(path, sizeof path, USERSTORE_MNT "/%s", name);
	if (access(path, R_OK))
		return 0;
	fz_var(doc);
	fz_var(page);
	fz_var(pm);
	fz_var(ok);
	fz_try(ctx) {
		doc = fz_open_document(ctx, path);
		page = fz_load_page(ctx, doc, 0);
		r = fz_bound_page(ctx, page);
		s = SCREEN_W / (r.x1 - r.x0);
		if (s * (r.y1 - r.y0) > SCREEN_H)
			s = SCREEN_H / (r.y1 - r.y0);
		pm = fz_new_pixmap_from_page(ctx, page, fz_scale(s, s), fz_device_gray(ctx), 0);
		gfx_blit(fz_pixmap_samples(ctx, pm), fz_pixmap_width(ctx, pm), fz_pixmap_height(ctx, pm),
		         fz_pixmap_stride(ctx, pm), (SCREEN_W - fz_pixmap_width(ctx, pm)) / 2,
		         (SCREEN_H - fz_pixmap_height(ctx, pm)) / 2);
		ok = 1;
	}
	fz_always(ctx) {
		fz_drop_pixmap(ctx, pm);
		fz_drop_page(ctx, page);
		fz_drop_document(ctx, doc);
	}
	fz_catch(ctx)
		logmsg("screensaver %s: %s", name, fz_caught_message(ctx));
	return ok;
}

/* One of Amazon's sleep pictures, picked at random, never twice in a row. */
static int stock_saver(void)
{
	static int last = -1;
	char names[64][64], path[300];
	DIR *d = opendir(STOCK_SAVER_DIR);
	struct dirent *e;
	int n = 0, i;

	if (!d)
		return 0;
	while ((e = readdir(d)) && n < 64)
		if (strstr(e->d_name, ".png") && strlen(e->d_name) < sizeof names[0])
			strcpy(names[n++], e->d_name);
	closedir(d);
	if (!n)
		return 0;
	if (last < 0)
		srand((unsigned)time(NULL) ^ (unsigned)getpid());
	i = rand() % n;
	if (n > 1 && i == last)
		i = (i + 1) % n;
	last = i;
	snprintf(path, sizeof path, "%s/%s", STOCK_SAVER_DIR, names[i]);
	return saver_image(path);
}

/* The e-ink refresh runs on after the ioctl returns: suspending or powering
 * off at once cuts it short, and the picture only shows after the wake-up. */
static void settle(void)
{
#ifndef HOST
	usleep(EINK_SETTLE_MS * 1000);
#endif
}

/* ---- the clock (clock.h) ------------------------------------------------------- */

static void tz_use(const char *tz)
{
	if (tz && *tz) {
		setenv("TZ", tz, 1);
		tzset();
	}
}

/* The system clock and the RTC to t. On the PC only the log says so. */
static int clock_write(long long t)
{
#if defined(__linux__) && !defined(HOST)
	struct timeval tv = { (time_t)t, 0 };
	struct rtc_time rt;
	struct tm tm;
	time_t tt = (time_t)t;
	int fd, ok;

	if (settimeofday(&tv, NULL)) {
		logmsg("clock: settimeofday: %s", strerror(errno));
		return -1;
	}
	gmtime_r(&tt, &tm);                    /* the RTC keeps UTC */
	memset(&rt, 0, sizeof rt);
	rt.tm_sec = tm.tm_sec, rt.tm_min = tm.tm_min, rt.tm_hour = tm.tm_hour;
	rt.tm_mday = tm.tm_mday, rt.tm_mon = tm.tm_mon, rt.tm_year = tm.tm_year;
	if ((fd = open(RTC_DEV, O_RDONLY)) < 0) {
		logmsg("clock: %s: %s", RTC_DEV, strerror(errno));
		return 0;                          /* the system clock is set all the same */
	}
	ok = ioctl(fd, RTC_SET_TIME, &rt) == 0;
	if (!ok)
		logmsg("clock: RTC_SET_TIME: %s", strerror(errno));
	close(fd);
	return 0;
#else
	(void)t;
	return 0;
#endif
}

/* The last real time on the drive: back to it after a restart whose RTC lost it. */
static void clock_save(void)
{
	char text[32];
	long long now = (long long)time(NULL);

	if (!clock_valid(now))
		return;
	snprintf(text, sizeof text, "%lld\n", now);
	file_put(CLOCK_FILE, text);
}

void clock_set(long long t, const char *tz)
{
	char text[80];
	long long was = (long long)time(NULL);

	if (!clock_valid(t))
		return;
	if (clock_write(t))
		return;
	snprintf(text, sizeof text, "%s\n", tz);
	file_put(TZ_FILE, text);
	tz_use(tz);
	snprintf(text, sizeof text, "%lld\n", t);
	file_put(CLOCK_FILE, text);
	logmsg("clock: set by a browser to %lld (%+lld s), time zone %s", t, t - was, tz);
}

/* At start: the time zone, and the last time known if the clock is behind it. */
static void clock_start(void)
{
	char text[80] = "";
	long long saved = 0, to;
	FILE *f;

	if ((f = fopen(TZ_FILE, "r"))) {
		if (fgets(text, sizeof text, f)) {
			text[strcspn(text, "\r\n")] = 0;
			tz_use(text);
		}
		fclose(f);
	}
	if ((f = fopen(CLOCK_FILE, "r"))) {
		if (fscanf(f, "%lld", &saved) != 1)
			saved = 0;
		fclose(f);
	}
	if ((to = clock_restore_to((long long)time(NULL), saved)) && !clock_write(to))
		logmsg("clock: behind the last time known; set to %lld (the RTC lost it)", to);
	else if (!clock_valid((long long)time(NULL)))
		logmsg("clock: not set yet; open the Wi-Fi transfer page to set it");
}

/* ---- the time from the network (clock_sync_due, "wifi.sh time") ----------- */

static int net_time_on;                        /* "wifi.sh time" running */

/* At start, or when the setting is switched on: ask the network for the time
 * in the background, if it is due. The keys go on working meanwhile. */
void net_time_start(void)
{
	char text[512] = "", ssid[64];
	long long last = 0;
	FILE *f;
	int has;

	if (net_time_on)
		return;
	if ((f = fopen(WIFI_TXT, "r"))) {
		size_t n = fread(text, 1, sizeof text - 1, f);
		text[n] = 0;
		fclose(f);
	}
	has = wifi_txt_ssid(text, ssid, sizeof ssid);
	if ((f = fopen(NET_TIME_FILE, "r"))) {
		if (fscanf(f, "%lld", &last) != 1)
			last = 0;
		fclose(f);
	}
	if (!clock_sync_due((long long)time(NULL), last, set.net_time, has))
		return;
	if (wifi_time_start()) {
		logmsg("clock: could not start wifi.sh time");
		return;
	}
	net_time_on = 1;
	logmsg("clock: asking the network for the time (%s)", ssid);
}

/* Each wait for a key: the answer, if it came. */
static void net_time_poll(void)
{
	char text[80];
	long long now;
	const char *tz;
	int r;

	if (!net_time_on || !(r = wifi_time_poll()))
		return;
	net_time_on = 0;
	now = (long long)time(NULL);
	if (r < 0 || !clock_valid(now)) {
		logmsg("clock: no time from the network (.lectio/wifi-time-log.txt)");
		return;
	}
	clock_write(now);                          /* ntpd set the system clock; now the RTC */
	snprintf(text, sizeof text, "%lld\n", now);
	file_put(CLOCK_FILE, text);
	file_put(NET_TIME_FILE, text);
	if (access(TZ_FILE, F_OK) && (tz = clock_default_tz(lang_italian()))) {
		snprintf(text, sizeof text, "%s\n", tz);   /* no browser gave one yet */
		file_put(TZ_FILE, text);
		tz_use(tz);
	}
	logmsg("clock: set from the network to %lld", now);
}

/* Before the Wi-Fi is needed elsewhere, the drive goes to a computer, or the
 * Kindle sleeps or switches off. */
void net_time_stop(void)
{
	if (!net_time_on)
		return;
	wifi_time_stop();
	net_time_on = 0;
	logmsg("clock: time from the network stopped");
}

/* The kernel's messages from the last suspend on, into SUSPEND_KLOG (only
 * the last suspend: the file is replaced each time). */
static void save_klog(void)
{
#ifdef __linux__
	int n = klogctl(10, NULL, 0), len;     /* SYSLOG_ACTION_SIZE_BUFFER */
	char *buf;
	const char *from;
	FILE *f;

	if (n <= 0 || !(buf = malloc(n)))
		return;
	if ((len = klogctl(3, buf, n)) > 0) {  /* SYSLOG_ACTION_READ_ALL */
		from = klog_last_suspend(buf, len);
		if (!from)
			from = len > 4096 ? buf + len - 4096 : buf;
		if ((f = fopen(SUSPEND_KLOG, "w"))) {
			fwrite(from, 1, buf + len - from, f);
			fclose(f);
		}
	}
	free(buf);
#endif
}

/* At start: a marker left over means the last suspend never resumed. */
static void suspend_check_previous(void)
{
	char text[64] = "", state[16];
	long when;
	FILE *f = fopen(SUSPEND_MARK, "r");

	if (!f)
		return;
	if (!fgets(text, sizeof text, f))
		text[0] = 0;
	fclose(f);
	remove(SUSPEND_MARK);
	if (suspend_mark_parse(text, state, sizeof state, &when) == 0)
		logmsg("suspend: the %s suspend at %ld never resumed; restarted %ld s later",
		       state, when, (long)time(NULL) - when);
}

/* The suspend is written by a child process that first touches the VFP
 * (the floating-point unit). Amazon's 2.6.31 kernel saves the VFP
 * registers at suspend only if the suspending task has the unit switched
 * on, and then forgets whose they were: registers Lectio still held only in
 * the unit (they are saved lazily, when another task needs it) were lost,
 * and Lectio got back an old copy. Home, waiting for a key, kept its text
 * size in one: after a suspend its menu came out with no text. The child's
 * first VFP instruction makes the kernel save Lectio's registers to memory,
 * from where they come back after the resume. (Linux fixed this in 2.6.39:
 * the state is saved for the task that owns the unit.) */
static void vfp_touch(void)
{
#if defined(__arm__) && defined(__ARM_FP)
	unsigned int fpscr;

	__asm__ volatile("vmrs %0, fpscr" : "=r"(fpscr));
	(void)fpscr;
#endif
}

/* 0 if the kernel took "state" and came back from it, else an errno. */
static int write_suspend(const char *state)
{
	pid_t pid = fork();
	int st, err;

	if (pid == 0) {
		int fd;

		vfp_touch();
		if ((fd = open(SUSPEND_PATH, O_WRONLY)) < 0)
			_exit(errno & 0xff ? errno & 0xff : 1);
		err = write(fd, state, strlen(state)) == (ssize_t)strlen(state) ? 0 : errno & 0xff ? errno & 0xff : 1;
		close(fd);
		_exit(err);
	}
	if (pid < 0)
		return errno ? errno : 1;
	while (waitpid(pid, &st, 0) < 0)
		if (errno != EINTR)
			return errno;
	return WIFEXITED(st) ? WEXITSTATUS(st) : EIO;
}

/* Suspend like the stock screensaver: "mem" (to RAM); the
 * write returns after the wake-up (power key). -1 if the kernel refused.
 * The log says what happened around it (suspend.h); the CPU's clock is set
 * right again afterwards (cpuboost_resync). */
static int sleep_now(const char *state)
{
	char mark[64];
	long t0 = (long)time(NULL);
	int err, ok, pct = -1, mah, ma;

	cpuboost_off(&boost);                  /* the governor's own minimum while asleep */
	battery_read(&pct, &mah, &ma);
	logmsg("suspend: %s, cpu %ld kHz (governor's %ld), battery %d%%", state, cpu_khz(),
	       read_long(CPUFREQ_DIR "/scaling_cur_freq"), pct);
	if (!suspend_mark_format(mark, sizeof mark, state, t0))
		file_put(SUSPEND_MARK, mark);
	sync();
	err = write_suspend(state);
	ok = !err;
	if (!ok)
		logmsg("suspend: %s: %s", SUSPEND_PATH, strerror(err));
	remove(SUSPEND_MARK);
	if (ok) {
		long cpu = cpu_khz(), gov = read_long(CPUFREQ_DIR "/scaling_cur_freq");

		cpuboost_resync(&boost);
		logmsg("suspend: resumed after %ld s; cpu %ld kHz (governor's %ld), after resync %ld (%ld)",
		       (long)time(NULL) - t0, cpu, gov, cpu_khz(), read_long(CPUFREQ_DIR "/scaling_cur_freq"));
		save_klog();
	}
	return ok ? 0 : -1;
}

/* Show the screensaver until a key (swallowed) or the USB cable, then put
 * back exactly what was on screen. The device sleeps meanwhile; if it
 * cannot, we poll as before. */
static void screensaver(void)
{
	static uint8_t saved[SCREEN_W * SCREEN_H];
	static const char *files[] = SAVER_FILES;
	long t0 = now_ms();
	int i, shown = 0, c = 0;

	reader_flush();                        /* the position, before the device may sleep */
	if (suspend_state(set.deep_sleep))
		net_time_stop();                   /* no Wi-Fi through a suspend */
	clock_save();
	memcpy(saved, screen, sizeof saved);
	gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255);
	if (set.saver == SAVER_COVER && reader_open && lib_last_read())   /* the book being read */
		shown = lib_cover(lib_last_read(), 0, 0, SCREEN_W, SCREEN_H);
	if (!shown && (set.saver == SAVER_COVER || set.saver == SAVER_KINDLE))
		shown = stock_saver();             /* away from a book: Amazon's pictures */
	for (i = 0; i < (int)(sizeof files / sizeof *files) && !shown && set.saver != SAVER_LOGO; i++)
		shown = saver_image(files[i]);
	if (!shown) {                          /* without deep sleep any key wakes it; from suspend only power */
		char title[128];
		int pct = browse_reading(title, sizeof title);
		gfx_logo_screen(suspend_state(set.deep_sleep) ? "Press power to wake" : "Press any key to wake",
		                pct >= 0 ? title : NULL, pct);
	}
	disp_flush(1);
	settle();                              /* let the panel finish before the CPU sleeps */
	/* Deep sleep is off by default: resuming without Amazon's powerd
	 * sometimes left the Kindle 4 hung. Without it the CPU idles here. */
	if (suspend_state(set.deep_sleep) && !sleep_now(suspend_state(set.deep_sleep))) {
		while (input_raw(300) >= 0)        /* swallow the key that woke us */
			;
	} else
		while ((c = input_raw(POLL_MS)) < 0 && !usb_online())
			;
	if (usb_online())
		c = -1;
	memcpy(screen, saved, sizeof saved);
	if (c >= 0)
		disp_flush(1);                     /* USB: its own screen comes next */
	saver_ms += now_ms() - t0;
}

int input_next(int timeout_ms)
{
	static struct key_filter repeat = KEY_FILTER_INIT;
	int c = input_raw(timeout_ms);
	long t = now_ms();

	net_time_poll();
	if (!last_key)
		last_key = t;
	if (c >= 0 ? cpuboost_key(&boost, t) : cpuboost_idle(&boost, t, CPU_BOOST_MS))
		if (profile_on)
			logmsg("cpu boost %s", boost.on ? "on" : "off");
	if (c < 0 && t - last_key >= SAVER_IDLE_MS) {
		screensaver();
		last_key = now_ms();
	}
	if (c >= 0)
		last_key = t;
	if (c < 0 || !key_filter(&repeat, c, input_time_ms))   /* by when the keys were pressed */
		return KNONE;
	return key_from_code(c);
}

static void make_dirs(void)
{
	/* the old name: rc.local moves these on the Kindle; this covers the PC builds */
	if (access(STATE_DIR, F_OK) && !access(USERSTORE_MNT "/.minios", F_OK))
		rename(USERSTORE_MNT "/.minios", STATE_DIR);
	mkdir(BOOKS_DIR, 0755);
	mkdir(STATE_DIR, 0755);
	mkdir(COVER_DIR, 0755);
}

static void sys_init(void)
{
#ifdef HOST
	/* PID 1 on the Kindle only; Linux mount() does not build on macOS */
#else
	setenv("PATH", "/sbin:/bin:/usr/sbin:/usr/bin", 1);
	mount("/", "/", NULL, MS_REMOUNT | MS_RDONLY, NULL);   /* all state is on the userstore */
	mount("proc", "/proc", "proc", 0, NULL);
	mount("sysfs", "/sys", "sysfs", 0, NULL);
	mount("tmpfs", "/dev", "tmpfs", 0, "mode=0755");
	mount("tmpfs", "/tmp", "tmpfs", 0, NULL);
	system("mdev -s");                     /* device nodes, see /etc/mdev.conf */
	usb_unexport();                        /* attach + mount the userstore */
	system("/etc/rc.local");               /* modules + install/restore triggers */
	system("mdev -s");                     /* nodes of the modules just loaded (keys) */
#endif
}

/* Stays on the panel while the Kindle is off: the last book, like Home. */
static void power_off(void)
{
	const char *last = lib_last_read();
	char batt[48] = "";
	const char *lines[2] = { "Press the power key to switch it on", batt };
	int pct, mah, ma, ax, ay, aw, ah;

	if (!battery_read(&pct, &mah, &ma))
		snprintf(batt, sizeof batt, tr("Battery: %d%%"), pct);
	net_time_stop();
	clock_save();
	gfx_status("Lectio", last ? -1 : ICON_POWER, "Lectio is off", lines, 2);
	gfx_status_art(&ax, &ay, &aw, &ah);       /* the cover where the theme puts the icon */
	if (last && !lib_cover(last, ax, ay, aw, ah))   /* without a book gfx_status drew the icon */
		gfx_icon(ICON_POWER, ax + aw / 2, ay + ah / 2);
	disp_flush(1);
	settle();
#ifdef HOST
	exit(0);
#else
	log_close();
	sync();
	umount(USERSTORE_MNT);
	reboot(RB_POWER_OFF);
#endif
}

static void usb_mode(void)
{
	char room[96] = "", charge[48] = "";
	const char *lines[4] = { "Copy books (EPUB, PDF, MOBI, TXT, FB2) into the books folder",
	                         "Eject the drive and unplug the cable to go back", room, charge };
	struct statvfs v;
	int pct, mah, ma;

	net_time_stop();                          /* nothing more written to the drive */
	if (!statvfs(USERSTORE_MNT, &v))          /* before the computer takes the drive */
		snprintf(room, sizeof room, tr("Free space: %ld MB  \xc2\xb7  %d books"),
		         (long)((unsigned long long)v.f_bavail * v.f_frsize / 1048576), browse_count());
	if (!battery_read(&pct, &mah, &ma) && ma > 0)
		snprintf(charge, sizeof charge, tr("Charging: %d%%"), pct);
	gfx_status("USB", ICON_USB, "Connected to a computer", lines, 4);
	disp_flush(1);
	usb_export();
	while (usb_online())
		input_raw(POLL_MS);                /* drain keys while the PC owns the files */
	usb_unexport();
	make_dirs();
	system("/etc/rc.local");               /* apply DO_INSTALL / DO_RESTORE copied by the PC */
	last_key = now_ms();                   /* the idle minute starts now */
}

/* The battery box: charge and how long the battery lasts at the current drain. */
int battery_box(void)
{
	int pct, mah, ma, m, key;
	char title[32], line[48];
	const char *items[] = { line };

	if (battery_read(&pct, &mah, &ma))
		return KNONE;
	logmsg("battery %d%% %d mAh %d mA", pct, mah, ma);
	snprintf(title, sizeof title, tr("Battery %d%%"), pct);
	if (ma > 0)
		snprintf(line, sizeof line, "Charging");
	else if (ma == 0)
		snprintf(line, sizeof line, "Estimating, try later");
	else {
		m = mah * 60 / -ma;
		snprintf(line, sizeof line, tr("About %d h %d min left"), m / 60, m % 60);
	}
	menu_run(title, items, 1, 0, &key);
	return key;
}

static int show_keys(void)
{
	char s[64];
	int c;

	for (;;) {
		if ((c = input_raw(-1)) < 0)
			continue;
		snprintf(s, sizeof s, "key code %d", c);
		printf("%s\n", s);
		fflush(stdout);
		logmsg("%s", s);
		gfx_message(s);
	}
}

/* ---- the screens ------------------------------------------------------------- */

static int ui(int keys)
{
	int pct, mah, ma, scr = SCR_HOME;

	if (!(ctx = fz_new_context(NULL, NULL, MUPDF_STORE)))
		return 1;
	fz_register_document_handlers(ctx);
	make_dirs();
	lang_init();
	settings_load();
	logmsg("lectio start");
	clock_start();
	suspend_check_previous();
	profile_check();
	if (cpuboost_init(&boost, CPUFREQ_DIR) == 0)
		logmsg("cpufreq: %s, %s-%s kHz; a key raises the minimum to the maximum",
		       boost.governor[0] ? boost.governor : "?", boost.min, boost.max);
	else if (CPUFREQ_DIR[0])
		logmsg("cpufreq: no %s or one clock only: no boost", CPUFREQ_DIR);
	if (disp_init() || input_init())
		logmsg("display or input init failed");
	gfx_init();
	if (keys || access(STATE_DIR "/keys", F_OK) == 0)
		return show_keys();
	if (!battery_read(&pct, &mah, &ma))
		logmsg("battery %d%% %d mAh %d mA", pct, mah, ma);
	mem_log("start");

	browse_start();                        /* Home at once; the drive is checked right after */
	net_time_start();                      /* in the background, if it is due */
	for (;;) {
		if (usb_online()) {
			usb_mode();
			browse_rescan();
			scr = SCR_HOME;
		}
		switch (scr) {
		case SCR_LIBRARY:  scr = library_run(); break;
		case SCR_FOLDERS:  scr = folders_run(); break;
		case SCR_SETTINGS: scr = settings_run(); break;
		case SCR_WIFI:     scr = transfer_run(); break;
		default:           scr = home_run(); break;
		}
		if (scr == SCR_POWER) {
			power_off();
			scr = SCR_HOME;
		} else if (scr == SCR_USB)
			scr = SCR_HOME;                /* usb_mode() runs at the top */
	}
}

int main(int argc, char **argv)
{
	if (getpid() == 1) {
		sys_init();
		log_close();                       /* PID 1 must not hold the drive busy */
		for (;;) {                         /* respawn the UI; reap every child */
			pid_t pid = fork();
			if (pid == 0)
				break;
			while (pid > 0 && wait(NULL) != pid)
				;
			sleep(1);
		}
	}
	return ui(argc > 1 && !strcmp(argv[1], "keys"));
}
