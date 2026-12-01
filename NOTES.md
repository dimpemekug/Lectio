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
| Suspend to RAM | with deep sleep on, the screensaver writes `mem` to `/sys/power/state` (`SUSPEND_PATH`); power key wakes; log shows `suspend: resumed` or the error. Off by default: resuming without Amazon's powerd once hung the Kindle 4 (README, Risks) | TBD |
| CPU clocking | cpufreq 160–800 MHz, governor `ondemand` (set by rc.local); Lectio raises `scaling_min_freq` to the maximum for 1 s after each key (`cpuboost.c`). The hardware DVFS of the core (`mxc_dvfs_core.0/enable`, also `busfreq.0` present) is turned **off** by rc.local: while on, the cpufreq driver ignores the governor and the CPU sat at 160 MHz through every refresh (page ~125 ms instead of ~20) | VERIFIED (2026-12-01, OTTIMIZZAZIONI.md); battery use without DVFS not yet measured |
| USBNetwork hack addresses | Kindle 192.168.15.244, PC 192.168.15.201 | DOC (hack default; check its config) |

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
