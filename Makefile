# lectio build. Run inside WSL2 Ubuntu (see INSTALL.md).
#
#   make toolchain      zig (userspace) + Ubuntu 14.04 chroot with gcc 4.7 (optional kernel)
#   make host test      PC build of the UI + unit tests (tests/README.md:
#                       also make perf, make e2e, make test-all)
#   make run-sim        the UI in a window (SDL2), books in sim/us/books
#   make lectio         static ARM binary
#   make release BACKUP=path/kindle-full.img
#                       dist/lectio-release.zip; the backup provides Amazon's kernel
#                       modules and the restore images (INSTALL.md)
#   make kernel         optional: our own build of Amazon's kernel (not installed)

ZIG_VER    = 0.13.0
MUPDF_VER  = 1.23.11
# zig for the machine doing the build (it cross-compiles for the Kindle)
ZIG_OS     = $(if $(filter Darwin,$(shell uname -s)),macos,linux)
ZIG_ARCH   = $(if $(filter arm64 aarch64,$(shell uname -m)),aarch64,x86_64)
ZIG_URL    = https://ziglang.org/download/$(ZIG_VER)/zig-$(ZIG_OS)-$(ZIG_ARCH)-$(ZIG_VER).tar.xz
MUPDF_URL  = https://mupdf.com/downloads/archive/mupdf-$(MUPDF_VER)-source.tar.gz
BUSYBOX_URL = https://busybox.net/downloads/binaries/1.31.0-defconfig-multiarch-musl/busybox-armv7l

# full eMMC image taken from the stock Kindle (INSTALL.md step 4)
BACKUP ?= backup/kindle-full.img
BACKUP_DIR = $(dir $(BACKUP))
# Amazon "Kindle Source Code Notice" tarball for Kindle 5th gen, firmware 4.1.4
# (only for `make kernel`):
# https://s3.amazonaws.com/kindledownloads/Kindle_src_4.1.4_3543630001.tar.gz
KINDLE_SRC ?= dl/kindle-src.tar.gz
KERNEL_DEFCONFIG ?= imx50_tequila_defconfig

TOP     := $(CURDIR)
# Relative paths: make cannot handle spaces, and the checkout may live in one
# ("App source"). MuPDF builds two levels down, in third_party/mupdf.
ZIG     = tools/zig/zig
ZIG_SUB = ../../tools/zig/zig
TARGET  = arm-linux-musleabihf -mcpu=cortex_a8
TRUSTY  = tools/trusty
KGCC    = $(TRUSTY)/usr/bin/arm-linux-gnueabi-gcc
KBUILD  = sudo sh -c 'mkdir -p $(TRUSTY)/minos && { mountpoint -q $(TRUSTY)/minos || mount --bind $(TOP) $(TRUSTY)/minos; } && chroot $(TRUSTY) /bin/sh /minos/scripts/kbuild.sh $$0 $$1'
CFLAGS  = -std=gnu11 -O2 -Wall -Wextra -Wno-unused-parameter -Ithird_party/mupdf/include
SRC     = src/main.c src/browse.c src/lang.c src/settings.c src/gfx.c src/library.c src/reader.c src/pos.c \
          src/libmeta.c src/bookcalc.c src/draw.c src/keys.c src/refresh.c src/meminfo.c src/notes.c src/cpuboost.c src/suspend.c src/clock.c \
          src/games.c src/sudoku.c src/checkers.c src/chess.c src/httpd.c src/wifi.c src/transfer.c src/osk.c src/wifipick.c
DEV_SRC = src/eink.c src/input.c src/usb.c
MUPDF_FLAGS = build=release shared=no HAVE_X11=no HAVE_GLUT=no HAVE_CURL=no \
              HAVE_TESSERACT=no HAVE_LEPTONICA=no XCFLAGS="-DTOFU_CJK"
MUPDF_ARM  = build/mupdf-arm/libmupdf.a build/mupdf-arm/libmupdf-third.a
MUPDF_HOST = build/mupdf-host/libmupdf.a build/mupdf-host/libmupdf-third.a
# macOS: MuPDF's zlib would #define fdopen away and clash with <stdio.h>
MUPDF_HOST_FLAGS = $(if $(filter Darwin,$(shell uname -s)),XCFLAGS="-DTOFU_CJK -Dfdopen=fdopen")

.PHONY: all toolchain host sim run-sim test lectio kernel rootfs release restore-images stock-modules stock-wifi list-configs clean

all: lectio

# ---- toolchains and third-party sources -------------------------------------
dl:
	mkdir -p dl

toolchain: tools/zig/zig
	sudo apt-get install -y build-essential genext2fs e2fsprogs zip

tools/zig/zig: | dl
	curl -fL -o dl/zig.tar.xz $(ZIG_URL)
	mkdir -p tools/zig && tar xJf dl/zig.tar.xz -C tools/zig --strip-components=1

# Lab126's 2.6.31 kernel only builds with a toolchain of its era.
$(KGCC):
	sudo apt-get install -y debootstrap
	sudo debootstrap --variant=buildd --components=main,universe \
		--include=gcc-4.7-arm-linux-gnueabi,u-boot-tools,bc,lzop,perl,libncurses5-dev \
		trusty $(TRUSTY) http://archive.ubuntu.com/ubuntu
	sudo ln -sf arm-linux-gnueabi-gcc-4.7 $(KGCC)
	sudo ln -sf arm-linux-gnueabi-cpp-4.7 $(TRUSTY)/usr/bin/arm-linux-gnueabi-cpp

third_party/mupdf/Makefile: | dl
	curl -fL -o dl/mupdf.tar.gz $(MUPDF_URL)
	mkdir -p third_party/mupdf && tar xzf dl/mupdf.tar.gz -C third_party/mupdf --strip-components=1

third_party/busybox: | dl
	mkdir -p third_party && curl -fL -o $@ $(BUSYBOX_URL) && chmod +x $@

# ---- lectio ------------------------------------------------------------------
$(MUPDF_ARM): third_party/mupdf/Makefile tools/zig/zig
	$(MAKE) -C third_party/mupdf $(MUPDF_FLAGS) OS=Linux CROSSCOMPILE=yes HAVE_OBJCOPY=no \
		CC="$(ZIG_SUB) cc -target $(TARGET)" CXX="$(ZIG_SUB) c++ -target $(TARGET)" \
		AR="$(ZIG_SUB) ar" OUT=../../build/mupdf-arm libs

$(MUPDF_HOST): third_party/mupdf/Makefile
	$(MAKE) -C third_party/mupdf $(MUPDF_FLAGS) $(MUPDF_HOST_FLAGS) OUT=../../build/mupdf-host libs

lectio: build/lectio
build/lectio: $(SRC) $(DEV_SRC) src/lectio.h src/games.h config.h $(MUPDF_ARM)
	$(ZIG) cc -target $(TARGET) -static -s $(CFLAGS) $(SRC) $(DEV_SRC) $(MUPDF_ARM) -lc++ -lm -o $@   # -s: no debug info

host: build/lectio-host
build/lectio-host: $(SRC) src/host.c src/lectio.h src/games.h config.h $(MUPDF_HOST)
	$(CC) -DHOST $(CFLAGS) $(SRC) src/host.c $(MUPDF_HOST) $(HOST_CXXLIB) -lm -o $@

# simulator: the host build in an SDL2 window (src/sim.c)
SDL_CFLAGS = $(shell sdl2-config --cflags)
SDL_LIBS   = $(shell sdl2-config --libs)
HOST_CXXLIB = $(if $(filter Darwin,$(shell uname -s)),-lc++,-lstdc++)
sim: build/lectio-sim
build/lectio-sim: $(SRC) src/sim.c src/lectio.h src/games.h config.h $(MUPDF_HOST)
	$(CC) -DHOST $(CFLAGS) $(SDL_CFLAGS) $(SRC) src/sim.c $(MUPDF_HOST) $(SDL_LIBS) $(HOST_CXXLIB) -lm -o $@

# sim/us is the simulated Kindle drive; .battery fakes the gas gauge
run-sim: build/lectio-sim
	mkdir -p sim/us/books sim/us/.battery
	test -f sim/us/.battery/battery_capacity || { echo 85 > sim/us/.battery/battery_capacity; \
		echo 784 > sim/us/.battery/battery_mAH; echo -60 > sim/us/.battery/battery_current; }
	test ! -d build/stock-screensavers || { rm -rf sim/stock-screensavers; cp -R build/stock-screensavers sim/; }
	cd sim && ../build/lectio-sim

# ---- tests (tests/README.md) -------------------------------------------------
# test: unit tests (no MuPDF) · perf: timings of the hot paths · e2e: the PC
# simulator driven through whole sessions · test-all: all three
TEST_CC  = $(CC) -std=gnu11 -O2 -Wall -Wextra -Wno-unused-parameter
TEST_HDR = $(wildcard src/*.h tests/support/*.h) config.h
SUPPORT  = tests/support/check.c tests/support/tmpdir.c
UNIT     = pos settings games library bookcalc draw keys lang refresh meminfo notes cpuboost suspend clock httpd wifistate osk
UNIT_BIN = $(UNIT:%=build/tests/%_test)

.PHONY: test perf e2e e2e-update test-all
test: $(UNIT_BIN)
	@fail=0; for t in $(UNIT_BIN); do ./$$t || fail=1; echo; done; \
	sh tests/unit/flash_test.sh || fail=1; echo; sh tests/unit/wifi_test.sh || fail=1; echo; \
	python3 -I tests/unit/kindle_bookmarks_test.py || fail=1; exit $$fail

build/tests/pos_test: tests/unit/pos_test.c src/pos.c $(SUPPORT) $(TEST_HDR)
build/tests/settings_test: tests/unit/settings_test.c src/settings.c $(SUPPORT) $(TEST_HDR)
build/tests/games_test: tests/unit/games_test.c src/sudoku.c src/checkers.c src/chess.c $(SUPPORT) $(TEST_HDR)
build/tests/library_test: tests/unit/library_test.c src/libmeta.c src/settings.c tests/support/fixtures.c tests/support/stubs.c $(SUPPORT) $(TEST_HDR)
build/tests/bookcalc_test: tests/unit/bookcalc_test.c src/bookcalc.c $(SUPPORT) $(TEST_HDR)
build/tests/draw_test: tests/unit/draw_test.c src/draw.c $(SUPPORT) $(TEST_HDR)
build/tests/keys_test: tests/unit/keys_test.c src/keys.c $(SUPPORT) $(TEST_HDR)
build/tests/lang_test: tests/unit/lang_test.c src/lang.c $(SUPPORT) $(TEST_HDR)
build/tests/refresh_test: tests/unit/refresh_test.c src/refresh.c src/draw.c $(SUPPORT) $(TEST_HDR)
build/tests/meminfo_test: tests/unit/meminfo_test.c src/meminfo.c $(SUPPORT) $(TEST_HDR)
build/tests/notes_test: tests/unit/notes_test.c src/notes.c $(SUPPORT) $(TEST_HDR)
build/tests/cpuboost_test: tests/unit/cpuboost_test.c src/cpuboost.c $(SUPPORT) $(TEST_HDR)
build/tests/suspend_test: tests/unit/suspend_test.c src/suspend.c $(SUPPORT) $(TEST_HDR)
build/tests/clock_test: tests/unit/clock_test.c src/clock.c $(SUPPORT) $(TEST_HDR)
build/tests/httpd_test: tests/unit/httpd_test.c src/httpd.c src/clock.c src/libmeta.c src/settings.c tests/support/stubs.c $(SUPPORT) $(TEST_HDR)
build/tests/wifistate_test: tests/unit/wifistate_test.c src/wifi.c tests/support/stubs.c $(SUPPORT) $(TEST_HDR)
build/tests/osk_test: tests/unit/osk_test.c src/osk.c $(SUPPORT) $(TEST_HDR)
$(UNIT_BIN):
	@mkdir -p build/tests
	$(TEST_CC) $(filter %.c,$^) -o $@

PERF_SRC = tests/perf/perf_test.c tests/perf/perf.c src/libmeta.c src/bookcalc.c src/draw.c src/pos.c src/settings.c src/httpd.c src/clock.c \
           tests/support/fixtures.c tests/support/stubs.c $(SUPPORT)
build/tests/perf_test: $(PERF_SRC) $(TEST_HDR)
	@mkdir -p build/tests
	$(TEST_CC) $(filter %.c,$^) -o $@
build/tests/render_perf: tests/perf/render_perf.c tests/perf/perf.c $(SUPPORT) $(TEST_HDR) $(MUPDF_HOST)
	@mkdir -p build/tests
	$(TEST_CC) -Ithird_party/mupdf/include $(filter %.c,$^) $(MUPDF_HOST) $(HOST_CXXLIB) -lm -o $@
perf: build/tests/perf_test build/tests/render_perf
	./build/tests/perf_test && ./build/tests/render_perf

# the e2e build: the PC backend with short delays, so a session runs in seconds
# (the real delays are covered by the unit tests); the SDL simulator alike
E2E_FLAGS = -DHOST -DKEY_REPEAT_MS=0 -DKEY_REPEAT_NAV_MS=0 -DCOUNT_IDLE_MS=50 -DSAVER_IDLE_MS=4000
build/lectio-e2e: $(SRC) src/host.c $(wildcard src/*.h) config.h $(MUPDF_HOST)
	$(CC) $(E2E_FLAGS) $(CFLAGS) $(SRC) src/host.c $(MUPDF_HOST) $(HOST_CXXLIB) -lm -o $@
build/lectio-sim-e2e: $(SRC) src/sim.c $(wildcard src/*.h) config.h $(MUPDF_HOST)
	$(CC) $(E2E_FLAGS) $(CFLAGS) $(SDL_CFLAGS) $(SRC) src/sim.c $(MUPDF_HOST) $(SDL_LIBS) $(HOST_CXXLIB) -lm -o $@
e2e: build/lectio-e2e build/lectio-sim-e2e
	python3 -I tests/e2e/run_e2e.py
e2e-update: build/lectio-e2e build/lectio-sim-e2e
	LECTIO_UPDATE_GOLDEN=1 python3 -I tests/e2e/run_e2e.py

test-all: test perf e2e

# ---- Amazon's pieces, cut from the backup ------------------------------------
# eMMC layout of this unit (NOTES.md, scripts/layout.env): p1 = system,
# p2 = diags system, diags kernel at byte 14946304. The main kernel at
# byte 266240 is never written by lectio.
restore-images: $(BACKUP_DIR)p1.img
$(BACKUP_DIR)p1.img: $(BACKUP)
	dd if=$(BACKUP) of=$(BACKUP_DIR)p1.img bs=32768 skip=1024 count=11200
	dd if=$(BACKUP) of=$(BACKUP_DIR)p2.img bs=32768 skip=12224 count=2048
	dd if=$(BACKUP) of=$(BACKUP_DIR)diags-kernel.img bs=512 skip=29192 count=10005
	cd $(BACKUP_DIR) && sha256sum p1.img p2.img diags-kernel.img > SHA256SUMS

stock-modules: build/stock-modules
build/stock-modules: $(BACKUP_DIR)p1.img
	rm -rf $@ && mkdir -p $@
	debugfs -R "rdump /lib/modules $@" $(BACKUP_DIR)p1.img

# Amazon's Wi-Fi firmware, wpa_supplicant and the glibc it needs (scripts/stockwifi.sh)
stock-wifi: build/stock-wifi
build/stock-wifi: $(BACKUP_DIR)p1.img scripts/stockwifi.sh
	sh scripts/stockwifi.sh $(BACKUP_DIR)p1.img $@

# Amazon's own sleep pictures, from the same backup (never in this repo)
stock-screensavers: build/stock-screensavers
build/stock-screensavers: $(BACKUP_DIR)p1.img
	rm -rf $@ build/600x800 && mkdir -p build
	debugfs -R "rdump /opt/amazon/screen_saver/600x800 build" $(BACKUP_DIR)p1.img
	mv build/600x800 $@

# ---- optional: our own kernel from Amazon's GPL source ------------------------
build/src/.unpacked:
	@test -f $(KINDLE_SRC) || { echo "Download the Kindle 4.1.4 GPL source to $(KINDLE_SRC)"; exit 1; }
	mkdir -p build/src && tar xf $(KINDLE_SRC) -C build/src
	cd build/src && for t in $$(find . -name 'linux-*.tar.*'); do tar xf $$t; done
	touch $@

list-configs: build/src/.unpacked
	@ls -d build/src/linux-*/arch/arm/configs/* | grep -i -e imx5 -e mx50 -e yoshi -e tequila || true

kernel: build/uImage
build/uImage: build/src/.unpacked kernel.config $(wildcard kernel/*.h kernel/linux/*.h) scripts/kbuild.sh $(KGCC)
	$(KBUILD) kernel $(KERNEL_DEFCONFIG)

# ---- rootfs and release ----------------------------------------------------------
rootfs: build/rootfs.img
build/rootfs.img: build/lectio build/stock-modules build/stock-screensavers build/stock-wifi third_party/busybox scripts/mkrootfs.sh $(wildcard rootfs/etc/*)
	sh scripts/mkrootfs.sh build/rootfs.img

# dist/lectio/ is copied as-is to the Kindle's USB drive as lectio-flash/
release: build/rootfs.img third_party/busybox
	rm -rf dist/lectio && mkdir -p dist/lectio
	cp build/rootfs.img build/lectio third_party/busybox dist/lectio/
	cp scripts/flash.sh scripts/discover.sh scripts/layout.env INSTALL.md NOTES.md dist/lectio/
	cd dist/lectio && sha256sum rootfs.img lectio busybox > SHA256SUMS
	cd dist && rm -f lectio-release.zip && zip -r lectio-release.zip lectio

clean:
	rm -rf build dist
