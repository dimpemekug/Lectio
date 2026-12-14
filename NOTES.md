# Lectio device notes: Kindle 4 NT (2011, non-touch)

Every hardware fact Lectio relies on, and how sure we are of it. Lectio is developed and
tested on **one Kindle 4 NT** (silver, serial `B00E…`, firmware 4.1.3). The Kindle 5th gen
(2012, black, serial `9023…`, firmware 4.1.4) is the device minios was written for; its facts
come from minios and Lectio has never run on one.

**Status:** `VERIFIED` = seen on the Kindle 4 NT · `MINIOS` = reported by minios for the Kindle
5th gen, not seen by Lectio · `DOC` = from community docs or Amazon's source, not seen ·
`TBD` = not known yet (`scripts/discover.sh` writes `lectio-facts.txt` to fill it in).
When a value is confirmed, change its status here and fix `config.h` or `layout.env` to match.

## Hardware
| Fact | Value | Status |
|---|---|---|
| SoC | Freescale i.MX508, ARM Cortex-A8 (VFPv3/NEON), cpufreq 160–800 MHz | VERIFIED (clock from the profile lines) |
| Display | 600×800 e-ink, i.MX508 EPDC + Lab126 `mxc_epdc_fb` driver, reached through the `eink_fb` shim on `/dev/fb0` | VERIFIED (log `fb0:` line, every refresh) |
| Input | physical keys only: 5-way, page keys both sides, Home, Menu, Back, Keyboard, Power | VERIFIED |
| Unit | Kindle 4 NT: serial prefix `B00E`, USB `1949:0004`, fw 4.1.3, kernel 2.6.31-rt11-lab126 | VERIFIED |
| Kindle 5th gen | serial prefix `9023`, USB `1949:0004`, fw 4.1.4, kernel 2.6.31 (Lab126); same disk layout and keys as the Kindle 4 NT | MINIOS |
| Board | "Tequila" (board id `003`, EVT2 `00309`); kernel `imx50_tequila_defconfig` (MACH_MX50_YOSHI), u-boot `imx50_yoshi_config` | DOC (Amazon GPL source) |
| RAM | 256 MB; the kernel sees 250 MB (`MemTotal` 255152 kB), ~210 MB free at start, ~190 MB with a book open | VERIFIED (log `mem` lines) |
| Storage | eMMC `/dev/mmcblk0` | VERIFIED |

## Boot and eMMC layout
The layout below is the one in `scripts/layout.env`. On the Kindle 4 NT it was read by
`discover.sh` and has been used by every install since; minios reports the same values for
the Kindle 5th gen.

| Fact | Value | Status |
|---|---|---|
| Boot ROM loads the image from eMMC; i.MX IVT at byte 0x400 (tag `d1`) | `UBOOT_OFFSET=1024` | DOC (i.MX50 reference manual) |
| Stock u-boot length (IVT boot_data) | → `UBOOT_MAX` | TBD (not needed: Lectio never writes u-boot) |
| Main kernel: uImage (magic `27 05 19 56`) | byte 266240 (`MAIN_KERNEL_OFFSET`); flash.sh checks it is there and never writes it | VERIFIED |
| Diags kernel: the next uImage | byte 14946304, 5122560 bytes (`DIAGS_KERNEL_*`); wiped by install | VERIFIED |
| Root filesystem partition | `/dev/mmcblk0p1`, 358400 KiB (`ROOTFS_MAX`), ext3 | VERIFIED |
| Diags partition | `/dev/mmcblk0p2`, 65536 KiB; wiped by install | VERIFIED |
| User storage ("USB drive") partition | `/dev/mmcblk0p4`, 1.45 GB FAT32, label `Kindle`; the FAT starts 8 KiB in (`USERSTORE_LOOP`) | VERIFIED |
| Bytes between u-boot and the main kernel may hold idme data (serial, board id) and the e-ink waveform | never written by Lectio: flash.sh's `guard()` refuses it while `RECOVERY_VERIFIED=0` | DOC |
| Kernel command line | Amazon's kernel and u-boot are kept; Lectio only replaces the root filesystem | VERIFIED |

## Display
| Fact | Value | Status |
|---|---|---|
| `/dev/fb0` 8 bpp grayscale, 600×800, line 600; `0x00` = white | `FB_INVERT 1` in config.h | VERIFIED |
| Whole-screen refresh `FBIO_EINK_UPDATE_DISPLAY` (0x46db), area refresh `FBIO_EINK_UPDATE_DISPLAY_AREA` (0x46dd) with the fast 1-bit or the gray waveform | eink.c | VERIFIED |
| Fast 1-bit waveform on anti-aliased text | leaves ghosts when the same rows change again and again (Settings: selection, the Tactical Info panel, Codex's italic, Classic's gray pills); Settings use the gray waveform for their boxes (`disp_update_gray`), which leaves none and does not flash | VERIFIED (2026-12-14) |
| Refresh cost with the CPU at 800 MHz: copy to fb0 5–6 ms, ioctl ~15 ms for a page, ~24 ms for one cover | OTTIMIZZAZIONI.md | VERIFIED (profile lines) |
| Waveform data: the Lab126 driver loads it from eMMC itself | none needed from us | VERIFIED (the panel works) |

## Keys (evdev codes)
Confirm with `./Lectio keys` over SSH on stock firmware (or create `.lectio/keys` on the USB drive under Lectio).

| Key | Code in config.h | Status |
|---|---|---|
| Input devices | `tequila-keypad` (102 104 109 139 158 191 193, and 29 = Keyboard key), `fiveway` (103 105 106 108 194), `volume` (114 115) | VERIFIED |
| 5-way up/down/left/right, centre | 103 / 108 / 105 / 106, 194 | VERIFIED |
| Page keys | right side: 191 next / 109 back; left side: 104 next / 193 back | VERIFIED |
| Home / Back / Menu | 102 / 158 / 139 | VERIFIED |
| Power | not an evdev key: the kernel sends the uevent `online@/devices/virtual/misc/yoshibutton` for each press (stock powerd reads it from the same netlink socket). `input.c` listens for it (`POWER_UEVENT` in config.h) and returns `K_POWER` 116 | VERIFIED |

## USB and power
| Fact | Value | Status |
|---|---|---|
| Mass-storage gadget | `g_file_storage file=/dev/mmcblk0p4` (2.6.31 has no `g_mass_storage`) | VERIFIED |
| Cable-detect file | `/sys/devices/platform/fsl-usb2-udc/connected` (`USB_ONLINE_PATHS`) | VERIFIED |
| `/proc/sysrq-trigger` | absent on stock 4.1.x (no MAGIC_SYSRQ); flash.sh skips the freeze because `/` is mounted ro | DOC (defconfig) |
| Charging gate | `arcotg_udc` only charges if the battery id is in `tequila_valid_ids` {12, 76, 140, 204} | DOC (`battery_id.h`) |
| Driver modules (all `=m`, loaded by `/etc/modules`) | e-ink: `eink_fb_waveform eink_fb_hal eink_fb_shim eink_fb_hal_fslepdc mxc_epdc_fb`; keys: `mxc_keyb tequila_keypad fiveway`; USB: `arcotg_udc g_file_storage` | VERIFIED |
| Suspend to RAM | with deep sleep on, the screensaver writes `mem` to `/sys/power/state` (`SUSPEND_PATH`); power key wakes; log shows `suspend: resumed after N s` or the error. Off by default: resuming without Amazon's powerd once hung the Kindle 4 (README, Risks). Diagnostics and what powerd does: section Suspend below | TBD |
| CPU clocking | cpufreq 160–800 MHz, governor `ondemand` (set by rc.local); Lectio raises `scaling_min_freq` to the maximum for 1 s after each key (`cpuboost.c`). The hardware DVFS of the core (`mxc_dvfs_core.0/enable`, also `busfreq.0` present) is turned **off** by rc.local: while on, the cpufreq driver ignores the governor and the CPU sat at 160 MHz through every refresh (page ~125 ms instead of ~20) | VERIFIED (2026-12-01, OTTIMIZZAZIONI.md); battery use without DVFS not yet measured |
| USBNetwork hack addresses | Kindle 192.168.15.244, PC 192.168.15.201 | DOC (hack default; check its config) |

## Suspend
What Amazon's system does, and what Lectio does without it (2026-12-13). Sources: powerd
disassembled from this unit's backup (`p1.img`, `/usr/bin/powerd`, settings in
`/etc/kdb.src/yoshi/system/daemon/powerd/`), and the Amazon 2.6.31 kernel source
(mirror: github.com/fread-ink/fread-kernel-k4).

| Fact | Value | Status |
|---|---|---|
| powerd states | active → screen saver (`t1_timeout` 600 s) → ready to suspend (`t2_timeout` 60 s, `r2s_grace_timeout` 5 s) → suspended. Before writing it sends the LIPC event `suspending` and waits for its clients by level (`suspend_levels` 0x4C0: framework 10, cmd 7, Wi-Fi 6: wifid unloads `ar6003`) | DOC (powerd, kdb) |
| powerd just before the write | waits the suspend grace; writes the RTC alarm (seconds) to `/sys/devices/platform/mxc_rtc.0/wakeup_enable`; checks the battery; syncs the logs; then `mem` to `/sys/power/state`. On resume: event `resuming`, cpufreq touched again after 30 s (`cpufreq_post_suspend_delay`). Its governor change is off on the Kindle 4 (`cpufreq_do_not_change` 1). It also reads `/proc/fiveway_wake` (was the 5-way the wake source?), writes `lock`/`unlock` to `/proc/keypad` and `/proc/fiveway`, and uses `FBIOBLANK` on `/dev/fb0` | DOC (disassembly) |
| Kernel on suspend (`arch/arm/mach-mx5/pm.c`) | `mem` = STOP with DDR self-refresh from iRAM code; `standby` = WAIT, `cpu_do_idle()`, no self-refresh. Before both it sets the CPU to 160 MHz but tells cpufreq it went to 800, and does not restore the clock on resume: cpufreq then believes it is at the maximum and neither ondemand nor a raised minimum ask for more. Lectio fixes it after each resume (`cpuboost_resync`: maximum lowered to the minimum and back, governor written again) | DOC (source); fix TBD on the Kindle |
| EPDC on suspend (`mxc_epdc_fb.c`) | blanks with powerdown, waits up to 5 s for the panel; on timeout the suspend is aborted (`-ETIMEDOUT`), not hung | DOC (source) |
| Watchdog | `mxc_wdt` always on (NOWAYOUT), 127 s, fed by the kernel itself. Its control word (`mxc_wdt_config`) sets WDZST (paused in STOP and DOZE) but **not WDW**: in WAIT mode it keeps counting. On suspend the driver stops feeding it. So `standby` (WAIT) resets the Kindle about 2 min after it goes to sleep; `mem` (STOP) is safe from it. The bits are write-once after probe | VERIFIED (2026-12-13: two standby suspends of 41 s and 8 s resumed, one longer was reset: `never resumed; restarted 137 s later`; source) |
| VFP on suspend (`arch/arm/vfp/vfpmodule.c`) | `vfp_pm_suspend` saves the floating-point registers only if the suspending task has the unit on, into that task, then forgets the owner: registers held lazily for another task are lost (Lectio's Home lost its text size). Lectio writes the suspend from a child that first runs `vmrs`, so the kernel saves Lectio's registers before | VERIFIED (menu text kept after resumes from Home) |
| Debug | no `CONFIG_PM_DEBUG`: no `/sys/power/pm_test`, no `pm_trace`. Lectio writes `.lectio/suspend-pending` (synced) before the write and removes it after; at start a leftover one is logged as `never resumed; restarted N s later`. After each resume the kernel's messages from `PM: Syncing filesystems` on go to `.lectio/suspend-dmesg.txt` | Lectio |
| Field reports | kindle-dash and weather-on-kindle4nt suspend with a bare `echo mem` for weeks, but with powerd still running (and Wi-Fi reloaded after); a mainline 6.6 port (github.com/qwert-Xx/kindle4nt-linux) has `mem` working with power-key and RTC wake | DOC (web) |

## Clock
| Fact | Value | Status |
|---|---|---|
| RTC | `rtc-mxc_v2` (PMIC MC13892), `/dev/rtc0`; the stock kernel has `CONFIG_RTC_HCTOSYS=y` from `rtc0`, so the system clock comes from it at boot. Unset, it counts from January 1970 (the log's times were ~1.2 million) | DOC (defconfig, log) |
| Stock | powerd keeps the time in `/var/local/system/last_time` (`SYS_TIME_FILE`) and sets it back if needed; the framework set the time from the network | DOC (powerd, kdb) |
| Lectio | the Wi-Fi transfer page posts the device's time and zone to `/time`; Lectio calls `settimeofday`, `RTC_SET_TIME` on `/dev/rtc0`, and keeps `.lectio/clock` and `.lectio/timezone` (POSIX TZ, `clock.c`). At start a clock behind `.lectio/clock` is set to it | TBD on the Kindle |
| Lectio, network | at start, if due (`clock_sync_due`: never, a week ago, or the clock not real) and `.lectio/wifi.txt` names a network: `wifi.sh time` connects, busybox `ntpd -q -n -p` (pool.ntp.org, time.cloudflare.com, 162.159.200.1; 15 s each) sets the system clock, then Wi-Fi off; Lectio writes the RTC and `.lectio/net-time`. DNS from the DHCP lease in `/tmp/wifi/resolv.conf`, which `/etc/resolv.conf` points to (the root is read-only). Its log: `.lectio/wifi-time-log.txt` | VERIFIED (2026-12-14: right time after the first start) |

## Wi-Fi
Used only by Home → Wi-Fi transfer (`src/transfer.c`): Lectio runs `sh /etc/wifi.sh on` in
the background and reads its progress from `/tmp/wifi/state` (`connecting`, `ready ADDRESS`,
`failed STEP`); on leaving it runs `wifi.sh off`, which also unloads the driver. Each
connection is logged in `.lectio/wifi-log.txt` (password never written); after a failed
association the whole wpa_supplicant output is in `.lectio/wifi-debug.txt`. The web server
(`src/httpd.c`) listens on port 80 only while the screen is open, and serves only the PIN
page until a browser types the 5-digit PIN shown on the Kindle (from `/dev/urandom`; the
browser then gets a 128-bit `lectio=` cookie, `HttpOnly`, `SameSite=Strict`). Five wrong PINs
lock the page until OK on the Kindle makes a new PIN and cookie. Plain HTTP: the PIN keeps
out the others on the network, not someone who can read its traffic. The network can be chosen
on the Kindle (`src/wifipick.c`): `wifi.sh scan` loads the driver, lists the networks in
range in `/tmp/wifi/scan` and switches off again (log: `.lectio/wifi-scan-log.txt`); the
password is typed on the on-screen keyboard (`src/osk.c`) and saved in `.lectio/wifi.txt`,
the same file a computer can edit. A separate test (`wifi.sh test`, below) connects once and
writes a report.

| Fact | Value | Status |
|---|---|---|
| Chip | Atheros AR6003 on SDIO; 2.4 GHz only | VERIFIED (2026-12-02: WPA2 network on 2422 MHz, -70 dBm) |
| Driver | Amazon's `ar6003.ko` (in `/lib/modules`, not in `/etc/modules`), loaded with Amazon's arguments `bmienable=1 wlaninitmode=3 enable_diversity=1`; ready when `wlan0` has a MAC (`is_wlan0_ready` in Amazon's `/etc/rc.d/functions`) | VERIFIED: insmod 0.1 s, `wlan0` ready 1.1 s later; `rmmod` 2.3 s, status 0 |
| Firmware | `/opt/ar6k/target/AR6003/hw2.1.1/bin/` (athwlan.bin, otp.bin, data.patch.hw3_0.bin, device.bin, calibration), asked for through the kernel's firmware loader. Amazon's udev answered from `/lib/firmware`, where `opt` points to `/opt`; Lectio sets `/sbin/mdev` as hotplug helper only while the driver loads | VERIFIED (the chip came up) |
| MAC address | the driver reads it itself (`mx50_mac_address`, idme) | VERIFIED (a real MAC, not the random one) |
| Supplicant | Amazon's `wpa_supplicant` v0.6.10, driver `wext`, with `wpa_cli` and `wpa_passphrase`: glibc 2.12.1 builds, run through their own loader in `/opt/wifi/lib` (`scripts/stockwifi.sh`); WPA/WPA2-PSK and open networks, no WPA3 | VERIFIED: WPA2-PSK-CCMP associated 1.1 s after start; scan level is an unsigned byte (186 = -70 dBm) |
| Address | busybox `udhcpc` with `/etc/udhcpc.sh` | VERIFIED: address in 3.5 s; whole test (on, DHCP, ping, off) 11.7 s |
| Association time | 2.7 s in the first run; 25.8 s in the second, where the first try ended in DISCONNECTED and wpa_supplicant scanned again after ~7 s. With the chip's power save on (its state after loading), two tries at -70 dBm kept being disconnected while associating for 45 s; with `iwconfig wlan0 power off` before wpa_supplicant, associated in 2.1 s at -60 dBm. wifi.sh waits up to 60 s | VERIFIED (2026-12-02, four runs); whether power save alone was the cause is not proven (the signal also differed) |
| Power save | `iwconfig wlan0 power off` works (status 0); Amazon's wifid has a "power save off" switch | VERIFIED |
| Scan | Amazon's `iwlist wlan0 scan` (wireless_tools 29, `libiw.so.29`) answers on the first try with the chip up and no wpa_supplicant; names keep every byte (`\xHH` escapes, decoded by `wifi_parse_scan`). If it lists nothing, wifi.sh falls back to `wpa_cli scan_results` (non-ASCII bytes of a name become `_` there) | VERIFIED (2026-12-02): whole scan, driver load to driver unloaded, 2.8 s; that iwlist rather than the fallback answered is inferred from the time (the fallback takes over 7 s); the next scan logs which one |
| Link | ping to the gateway 8–11 ms, no loss; the firmware is asked for by absolute path (`/opt/ar6k/...`) | VERIFIED |
| Stock unload | Amazon reboots the Kindle if `modprobe` or `modprobe -r` of the driver takes over 120 s (`reboot_on_hang` in `/etc/init.d/wifi`): loading and unloading can hang | DOC |

**Running the test.** On the Kindle drive, create `.lectio/wifi.txt` with two lines,
`ssid=NAME` and `password=PASSWORD` (no password line for an open network), and an empty
file `lectio-flash/WIFI_TEST`. Eject and unplug: the test starts in the background and takes
about a minute; the books stay usable meanwhile. Wait two minutes before plugging the cable
in again, then read `lectio-flash/wifi-test.log`: each line has the seconds since the start;
the last line is `RESULT: OK` or the step that failed (configuration, driver, supplicant,
association, dhcp, gateway), and before it the kernel's messages about the chip. Wi-Fi is
off again at the end, also after a failure. The password is never written to the log.

## Building and installing
| Fact | Value |
|---|---|
| Built on | macOS (Apple Silicon) with zig 0.13 for macOS and Homebrew `genext2fs` + `e2fsprogs` (`tune2fs` from `/opt/homebrew/opt/e2fsprogs/sbin`) |
| First install | `flash.sh install` over USBNetwork (INSTALL.md) |
| Updates | `DO_INSTALL` in `lectio-flash/`, then unplug; `flash.log` says `install done` |
| What works | library, EPUB and PDF reader, page keys, screensaver, power off and on, games, USB drive mode, updates |

## Recovery
| Fact | Value | Status |
|---|---|---|
| No serial console (user won't solder) | so recovery must be USB-only | user decision |
| i.MX USB serial-downloader mode, used by `imx_usb_loader` and MobileRead's "Kubrick" | **enters without soldering**: Kindle off (Lectio's power-off screen), USB cable to the computer, hold the 5-way **Down**, press **Power**, keep Down held ~15 s. The screen does not change; the computer sees USB `15a2:0052` "NS Blank CODEX" (Freescale). Out of it: hold Power ~20 s, Lectio starts again | VERIFIED (twice, 2026-11-29). Writing an image back through it is **not tried yet** |
| Stage 2 (u-boot) is allowed only after an image has been written back through USB recovery | `guard()` in flash.sh refuses every raw eMMC write outside the diags kernel slot (u-boot, idme, waveform, Amazon's kernel) while `RECOVERY_VERIFIED=0` in `layout.env`; `tests/unit/flash_test.sh` checks it | design, enforced since 2026-12-01 |

## Source
- Amazon GPL source: `https://s3.amazonaws.com/kindledownloads/Kindle_src_4.1.4_3543630001.tar.gz`. Older releases are at `https://kindle.s3.amazonaws.com/Kindle_src_<ver>.tar.gz`.
- The 4.1.4 kernel tarball lacks `boardid.h`, `battery_id.h`, `llog.h`, `linux/einkfb.h` and `linux/kindle_version.h`. The first four are copied from `Kindle_src_5.0.0` into `kernel/`. `boardid.h` adds the YOSHI/FINKLE ids that 4.1.4 still references. `kindle_version.h` is ours.
- Toolchain: an Ubuntu 14.04 chroot with gcc 4.7 (`make toolchain`). Newer gcc and make fail on this kernel.

## Software constraints
- The EPDC driver exists only in Amazon's GPL kernel (2.6.31); mainline Linux has none for i.MX508. We build our own kernel from that source.
- glibc ≥ 2.26 refuses kernels < 3.2, so userspace is static musl (zig 0.13, `arm-linux-musleabihf`, Cortex-A8). musl's `system()` uses `pipe2` (kernel ≥ 2.6.27): OK.
- `devtmpfs` arrived in 2.6.32, so `/dev` is a tmpfs filled by `mdev -s`.
- Busybox has no `fsck.vfat`. If the PC is unplugged without ejecting, Linux still mounts the dirty FAT volume.
- Lectio mounts `/` read-only; all state (positions, cover cache, log) is on the USB drive under `.lectio/`.

## Log
- 2026-10-22 (minios): project created for the Kindle 5th gen; unit identified over USB (serial 9023…, fw 4.1.4). Kernel 2.6.31-rt11-lab126 (uImage 3.76 MB) and u-boot (64 KB) build from the 4.1.4 source.
- 2026-11-28: Kindle 4 NT (silver, fw 4.1.3) report: same layout and key codes; the power key comes as a `yoshibutton` uevent, now read by input.c. Lectio installed and working on that unit.
- 2026-11-29: RAM from the log's `mem` lines on the Kindle 4 NT: 250 MB seen by the kernel, Lectio peaks at ~26 MB; `MUPDF_STORE` raised to 64 MB.
- 2026-11-29: USB recovery mode entered without soldering (5-way Down + Power, cable to a computer): USB `15a2:0052` seen twice; Power held ~20 s brings Lectio back.
- 2026-12-01: `RECOVERY_VERIFIED` gate added to flash.sh (it was described here but missing): only p1, p2 and the diags kernel slot can be written until recovery is verified.
- 2026-12-01: slow refreshes traced to the hardware DVFS of the core (CPU at 160 MHz during refreshes); rc.local now turns it off, and a page turn costs ~20 ms of Lectio's time instead of ~125.
- 2026-12-01: these notes rewritten around the Kindle 4 NT, the only unit Lectio runs on; the Kindle 5th gen facts are marked MINIOS.
- 2026-12-02: Wi-Fi test added (`WIFI_TEST`): Amazon's AR6003 driver, firmware and wpa_supplicant in the system image, loaded only for the test. First run on the Kindle 4 NT: `RESULT: OK` (connected, DHCP address, gateway answers, driver unloaded). `tail` and `rmdir` were missing from the system, so the ping and kernel lines were empty; added.
- 2026-12-02: network chosen on the Kindle: scan in 2.8 s, the saved network chosen from the list, password kept, connected in 2.5 s.
- 2026-12-13: after a `mem` suspend from Home, the menu lost its text at the first key (from a book it did not). Not the display: Lectio's own screen had no menu text (saved and looked at), its text size was 0. Cause: Amazon's kernel (`arch/arm/vfp/vfpmodule.c`, `vfp_pm_suspend`) saves the VFP registers only when the suspending task has the unit on, then clears whose they were; Lectio's registers, still only in the unit (saved lazily), were lost, and Lectio got an older copy back. Home, waiting for a key, kept its text size in one; entered again (from a book) it loaded it afresh. Fixed upstream in 2.6.39. Lectio now writes the suspend from a child that first runs a VFP instruction, which makes the kernel save Lectio's registers (`write_suspend` in main.c). Ruled out on the way: the EPDC registers, working buffer and waveform, VCOM, temperature, clocks and pins, stray DMA into memory (a 120 MB pattern stayed intact).
- 2026-12-14: time from the network at start (section Clock) tried on the Kindle: the right time after the first start. Settings ghosted in every theme while moving the selection, from the fast 1-bit waveform; with the gray one, none.
- 2026-12-13: suspend studied (section Suspend): the CPU clock set right after each resume, and diagnostics in the log. A Light (`standby`) choice was tried on the Kindle 4 NT and removed: the watchdog resets the Kindle after ~2 min in it. Deep sleep (`mem`) still to be tried (tests/README.md, check 14).
- 2026-12-02: Wi-Fi transfer on the Kindle: two connections failed at association (repeated disconnects while associating, -70 dBm); with power save off and 60 s, connected in 3.6 s (DHCP included), a book deleted and a PDF uploaded from a browser; library index updated.
- 2026-12-02: PIN on the Kindle 4 NT: shown on the transfer screen, typed in a phone browser, the book list opened.
- 2026-12-02: second Wi-Fi run, full log: `RESULT: OK`, connected after one failed association (25.8 s), gateway ping 9.5 ms average, driver unloaded in 0.5 s.
