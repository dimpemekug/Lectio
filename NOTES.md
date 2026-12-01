# Lectio device notes: Kindle 5th gen (2012, non-touch)

Every hardware fact Lectio relies on, and how sure we are of it.
**Status:** `VERIFIED` = seen on this unit · `DOC` = from community docs or source, not yet seen on this unit · `TBD` = fill in from `lectio-facts.txt` (written by `scripts/discover.sh`).
When a value is confirmed, change its status here and fix `config.h` or `layout.env` to match.

## Hardware
| Fact | Value | Status |
|---|---|---|
| SoC | Freescale i.MX508, ARM Cortex-A8 (VFPv3/NEON) | DOC (user) |
| Display | 600×800 e-ink, i.MX508 EPDC + Lab126 `mxc_epdc_fb` driver | DOC (user) |
| Input | physical keys only: 5-way, page keys both sides, Home, Menu, Back, Keyboard, Power | DOC (user) |
| Unit | serial prefix `9023` = Kindle 5th gen (2012, black); USB `1949:0004` | VERIFIED (USB descriptor) |
| Stock firmware | 4.1.4, Linux 2.6.31 (Lab126) | VERIFIED (user, Settings) |
| Board | "Tequila" (board id `003`, EVT2 `00309`); kernel `imx50_tequila_defconfig` (MACH_MX50_YOSHI), u-boot `imx50_yoshi_config` | DOC (Amazon GPL source): check `board` section |
| RAM | 256 MB; the kernel sees 250 MB (`MemTotal` 255152 kB), ~210 MB free at start, ~190 MB with a book open | VERIFIED (log `mem` lines, Kindle 4 NT) |
| Storage | eMMC `/dev/mmcblk0` | DOC |

## Boot and eMMC layout
| Fact | Value | Status |
|---|---|---|
| Boot ROM loads the image from eMMC; i.MX IVT at byte 0x400 (tag `d1`) | `UBOOT_OFFSET=1024` | DOC (i.MX50 reference manual): check `ivt` section |
| Stock u-boot length (IVT boot_data) | → `UBOOT_MAX` | TBD |
| Main kernel: uImage (magic `27 05 19 56`) at a raw offset | → `KERNEL_OFFSET` | TBD (`uimage-scan`) |
| Kernel slot size (up to the next uImage, which is likely the diags kernel) | → `KERNEL_MAX` | TBD |
| Root filesystem partition | `/dev/mmcblk0p1` (ext3) | DOC, TBD size → `ROOTFS_MAX` |
| User storage ("USB drive") partition | `/dev/mmcblk0p4` (FAT) → `USERSTORE_DEV` in config.h | DOC, TBD |
| Bytes between u-boot and kernel may hold idme data (serial, board id) and the e-ink waveform | never written by Lectio except during restore | DOC: confirm before stage 2 |
| Kernel command line | built into our kernel: `consoleblank=0 rootwait ro ip=off root=/dev/mmcblk0p1 debug eink=fslepdc video=mxcepdcfb:E60,bpp=8` | DOC (defconfig); stock u-boot may override: check `cmdline` |

## Display (mxcfb)
| Fact | Value | Status |
|---|---|---|
| `/dev/fb0` 8 bpp grayscale, 0 = black | `FB_INVERT 0` | DOC: Lectio logs the real fb info to `.lectio/log.txt` |
| Refresh ioctl `MXCFB_SEND_UPDATE = _IOW('F', 0x2E, struct mxcfb_update_data)` | eink.c tries the Lab126 struct with the `hist_*` fields first, then the short one; the log says which worked | DOC (KOReader `mxcfb-kindle.h`) |
| `WAVEFORM_MODE_AUTO` 257, `UPDATE_MODE_PARTIAL/FULL` 0/1, `TEMP_USE_AMBIENT` 0x1000 | config.h | DOC (KOReader) |
| Waveform data: the Lab126 driver loads it from eMMC itself | none needed from us | DOC: confirm the panel works after stage 1 |

## Keys (evdev codes)
Confirm with `./Lectio keys` over SSH on stock firmware (or create `.lectio/keys` on the USB drive under Lectio).

| Key | Code in config.h | Status |
|---|---|---|
| 5-way up/down/left/right | 103 / 108 / 105 / 106 | DOC (standard evdev) |
| 5-way centre | 194 | DOC (MobileRead keymap for K3/K4) |
| Page forward | 191 | DOC (MobileRead) |
| Page back | 193 | DOC (MobileRead) |
| Home / Back / Menu | 102 / 158 / 139 | DOC |
| Power | not an evdev key: the kernel sends the uevent `online@/devices/virtual/misc/yoshibutton` for each press (stock powerd reads it from the same netlink socket). `input.c` listens for it (`POWER_UEVENT` in config.h) and returns `K_POWER` 116 | VERIFIED on a Kindle 4 NT (fw 4.1.3) |

## USB and power
| Fact | Value | Status |
|---|---|---|
| Mass-storage gadget | `g_file_storage file=/dev/mmcblk0p4` (2.6.31 has no `g_mass_storage`) | DOC: check `usb-gadget` section |
| Cable-detect file | first of `USB_ONLINE_PATHS` in config.h that exists | TBD (`power-supply` section) |
| `/proc/sysrq-trigger` | absent on stock 4.1.4 (no MAGIC_SYSRQ); flash.sh skips the freeze because `/` is mounted ro; our kernel enables it | DOC (defconfig) |
| Charging gate | `arcotg_udc` only charges if the battery id is in `tequila_valid_ids` {12, 76, 140, 204} | DOC (`battery_id.h`): check `battery` section |
| Driver modules (all `=m`, must be loaded by `/etc/modules`) | e-ink: `eink_fb_waveform eink_fb_hal eink_fb_shim eink_fb_hal_fslepdc mxc_epdc_fb`; keys: `mxc_keyb tequila_keypad fiveway`; USB: `arcotg_udc g_file_storage` | DOC (our build): order from `modules` section |
| Suspend to RAM | screensaver writes `mem` to `/sys/power/state` (`SUSPEND_PATH`); power key wakes; log shows `suspend: resumed` or the error | DOC (stock powerd does the same): TBD |
| CPU clocking | cpufreq 160–800 MHz, governor `ondemand` (set by rc.local); Lectio raises `scaling_min_freq` to the maximum for 1 s after each key (`cpuboost.c`). The hardware DVFS of the core (`mxc_dvfs_core.0/enable`, also `busfreq.0` present) is turned **off** by rc.local: while on, the cpufreq driver ignores the governor and the CPU sat at 160 MHz through every refresh (page ~125 ms instead of ~20) | VERIFIED (Kindle 4 NT, 2026-12-01, OTTIMIZZAZIONI.md); battery use without DVFS not yet measured |
| User storage size | 1.45 GB FAT32, label `Kindle` | VERIFIED (Windows) |
| USBNetwork hack addresses | Kindle 192.168.15.244, PC 192.168.15.201 | DOC (hack default; check its config) |

## Kindle 4 NT (2011, silver) report
Seen on one unit: serial prefix `B00E`, USB `1949:0004`, fw 4.1.3, kernel 2.6.31-rt11-lab126.

| Fact | Value |
|---|---|
| eMMC layout | identical to `layout.env`: uImage at 266240 and 14946304, `mmcblk0p1` = 358400 KiB, `mmcblk0p2` = 65536 KiB, user storage 1.45 GB FAT32 |
| Input devices | `tequila-keypad` (102 104 109 139 158 191 193, and 29 = Keyboard key), `fiveway` (103 105 106 108 194), `volume` (114 115) |
| Keys | every `K_*` code in config.h confirmed with `Lectio keys`; right side: 191 next / 109 back, left side: 104 next / 193 back |
| Power key | uevent only, see Keys above |
| Built and installed | `make release` on macOS (Apple Silicon) with zig 0.13 for macOS and Homebrew `genext2fs` + `e2fsprogs`; `flash.sh install` over USBNetwork |
| After install | library, EPUB reader, page keys, screensaver + suspend and wake with Power, power off and on, games: all work (user report) |

## Recovery
| Fact | Value | Status |
|---|---|---|
| No serial console (user won't solder) | so recovery must be USB-only | user decision |
| i.MX USB serial-downloader mode, used by `imx_usb_loader` and MobileRead's "Kubrick" | **enters without soldering**: Kindle off (Lectio's power-off screen), USB cable to the computer, hold the 5-way **Down**, press **Power**, keep Down held ~15 s. The screen does not change; the computer sees USB `15a2:0052` "NS Blank CODEX" (Freescale). Out of it: hold Power ~20 s, Lectio starts again | VERIFIED (twice, Kindle 4 NT, 2026-11-29). Writing an image back through it is **not tried yet** |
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
- 2026-10-22: project created. No device facts verified yet; every value above is DOC or TBD.
- 2026-10-22: unit identified over USB (serial 9023…, fw 4.1.4). Kernel 2.6.31-rt11-lab126 (uImage 3.76 MB) and u-boot (64 KB) build from the 4.1.4 source.
- 2026-11-28: Kindle 4 NT (silver, fw 4.1.3) report: same layout and key codes; the power key comes as a `yoshibutton` uevent, now read by input.c. Lectio installed and working on that unit.
- 2026-11-29: RAM from the log's `mem` lines on the Kindle 4 NT: 250 MB seen by the kernel, Lectio peaks at ~26 MB; `MUPDF_STORE` raised to 64 MB.
- 2026-11-29: USB recovery mode entered without soldering (5-way Down + Power, cable to a computer): USB `15a2:0052` seen twice; Power held ~20 s brings Lectio back.
- 2026-12-01: `RECOVERY_VERIFIED` gate added to flash.sh (it was described here but missing): only p1, p2 and the diags kernel slot can be written until recovery is verified.
- 2026-12-01: slow refreshes traced to the hardware DVFS of the core (CPU at 160 MHz during refreshes); rc.local now turns it off, and a page turn costs ~20 ms of Lectio's time instead of ~125.
