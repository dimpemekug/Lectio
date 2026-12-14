/* lectio: every layout, timing and device number lives here.
 * Values marked VERIFY come from community docs, not this unit; confirm
 * them with `lectio keys` / scripts/discover.sh and record in NOTES.md. */
#ifndef CONFIG_H
#define CONFIG_H

/* screen */
#define SCREEN_W            600
#define SCREEN_H            800
#define FB_INVERT           1      /* eink_fb: 0x00 = white (verified on device) */

/* home screen */
#define HEADER_TEXT         "All books"
#define HEADER_H            72
#define HEADER_PX           36
#define GRID_COLS           3
#define GRID_ROWS           3
#define GRID_MARGIN         18     /* left/right/bottom page margin */
#define GRID_GAP            14     /* space between cells */
#define BAND_H              46     /* black title band at bottom of cover */
#define BAND_PX             16     /* title font size */
#define BAND_PAD            6
#define SEL_BORDER          5      /* selection frame thickness */
#define FOOTER_H            28     /* "1 / 3" under the grid */
#define FOOTER_PX           16
#define FONT_NAME           "Helvetica"

/* reader */
#define READER_EM           22     /* EPUB body font size, px */
#define READER_MARGIN       24     /* px around reflowed EPUB text */
#define PDF_MARGIN          6      /* px around a PDF page cropped to its content */
#define PDF_OVERLAP         40     /* px repeated between pieces of a tall PDF page */
#define PDF_SQUEEZE         10     /* % too tall that is shrunk to fit instead of split */
/* reader settings (settings.c): each one picks an entry of its table */
#define SET_FONTS           7
#define SET_FONT_PX         { 16, 18, 20, 22, 24, 28, 32 }   /* EPUB body size, px */
#define SET_FONT_DEFAULT    3      /* 22 px */
#define SET_MARGINS         3
#define SET_MARGIN_PX       { 12, 24, 40 }                   /* small, medium, large */
#define SET_SPACINGS        3
#define SET_SPACING_PCT     { 0, 140, 170 }                  /* line height %, 0 = the book's own */
#define SET_REFRESHES       5
#define SET_REFRESH_PAGES   { 1, 3, 6, 10, 20 }              /* page changes between full refreshes */
#define SET_REFRESH_DEFAULT 2      /* every 6 pages (PDF halves do not count) */
#define STATUS_H            26     /* reader status bar at the bottom */
#define STATUS_PX           14
#define BOOKMARK_MAX        40     /* per book */
#define PROGRESS_H          5      /* reading progress bar on a library cover */
#define NIGHT_BLACK         40     /* night mode: darker than this turns black, */
#define NIGHT_WHITE         170    /* lighter than this full white */
#define SPEED_DEFAULT_MS    60000  /* time on a page before lectio has measured you */
#define SPEED_MIN_MS        3000   /* faster page turns are flicking, not reading */
#define SPEED_MAX_MS        300000 /* slower ones are pauses */
#ifndef COUNT_IDLE_MS
#define COUNT_IDLE_MS       600    /* count page numbers only after this long without a key */
#endif
#define POS_SAVE_PAGES      10     /* write the position after this many page turns, */
#define POS_SAVE_MS         60000  /* or this long; always on closing, sleep and USB */

/* RoundedRaff-style screens (after CrossPoint's theme, PR #918) */
#define UI_SIDE             20     /* left/right padding */
#define UI_HEADER_H         60
#define UI_TITLE_PX         24     /* bold header title */
#define UI_SMALL_PX         15     /* subtitles, battery, key hints */
#define UI_ROW_PX           20     /* list titles */
#define UI_ROW_H            64     /* list row with a subtitle */
#define UI_ROW_R            16     /* radius of the selected row card */
#define UI_HINTS_H          44     /* key hints at the bottom */
#define UI_TAB_H            46
#define UI_TILE_R           20     /* home cover tile */
#define UI_TILE_GRAY        222
#define UI_HOME_COVER_W     150    /* the cover on Home, classic and Codex */
#define UI_HOME_COVER_H     220
#define UI_STATUS_TILE_H    330     /* USB, power off, preparing covers */
#define UI_POPUP_R          18
#define UI_POPUP_PAD        24
#define UI_FRAME            2
#define UI_MENU_ROW         50

/* overlay menus (Menu key) */
#define MENU_W              360
#define MENU_ROW            56     /* height of the title and of each entry */
#define MENU_PX             24
#define MENU_BORDER         3
#define MENU_ROWS_MAX       12     /* longer lists scroll */
#define MENU_WIDE           (SCREEN_W - 40)   /* contents, bookmarks */

/* games: everything is pure black/white so fast refreshes show it exactly */
#define GAME_TITLE_PX       22     /* "Sudoku - Medium" above the board */
#define GAME_STATUS_PX      22     /* message line under the board */
#define END_PX              44     /* "Solved", "You win" */
#define CURSOR_W            3      /* cursor frame thickness */
#define SDK_CELL            60
#define SDK_THIN            1
#define SDK_THICK           3
#define SDK_PX              36     /* digit size */
#define SDK_CLUES           { 40, 32, 26 }   /* Easy, Medium, Hard */
#define SDK_CLUE_SLACK      2      /* accept this many clues over the target */
#define SDK_GEN_MS          1500   /* give up improving a puzzle after this */
#define CK_SQ               68
#define CK_PIECE_R          26
#define CK_OUTLINE          3      /* white piece outline */
#define CK_KING_R           14     /* king ring: outer radius, CK_OUTLINE thick */
#define CK_DOT_R            7      /* legal destination */
#define CK_SEL_W            7      /* selected piece frame */
#define CK_DEPTH            { 2, 4, 6 }      /* Easy, Normal, Hard */
#define CK_AI_MS            1500   /* iterative deepening stops here */
#define CK_EASY_RANDOM      20     /* % of Easy moves picked at random */
#define CK_UNDO             128    /* positions kept for Undo */
/* chess strength per Elo entry. The Elo numbers are rough guesses: tune
 * depth/random/noise after playing on the device. */
#define CHESS_ELO           { 400, 600, 800, 1000, 1200, 1400, 1600, 1800, 2000 }
#define CHESS_DEPTH         {   1,   1,   2,    2,    3,    3,    4,    5,   64 }
#define CHESS_RANDOM        {  40,  20,  10,    5,    0,    0,    0,    0,    0 }  /* % random moves */
#define CHESS_NOISE         { 300, 200, 150,  100,   60,   30,   10,    0,    0 }  /* root score noise, cp */
#define CHESS_LEVEL         4      /* default: 1200 */
#define CHESS_AI_MS         3000   /* iterative deepening stops here */
#define CHESS_UNDO          128
#define CH_PX               60     /* piece glyph size (board squares are CK_SQ) */

/* battery (built-in yoshi_battery gas gauge driver) and screensaver */
#ifdef HOST
#define BATTERY_DIR         "us/.battery"
#else
#define BATTERY_DIR         "/sys/devices/system/*/*"   /* glob; yoshi_battery/yoshi_battery0 */
#endif
#define BATT_W              36     /* battery icon body */
#define BATT_H              20
#define BATT_PX             20     /* "78%" next to it */
#ifndef SAVER_IDLE_MS
#define SAVER_IDLE_MS       60000  /* no key for this long: screensaver (and suspend) */
#endif
#define MUPDF_STORE         (64 << 20)   /* MuPDF's cache: ~190 MB stay free with a PDF open (log "mem") */
#ifdef HOST
#define MEMINFO_FILE        "us/.proc/meminfo"   /* absent on the PC unless a test makes it */
#define PROC_STATUS_FILE    "us/.proc/status"
#else
#define MEMINFO_FILE        "/proc/meminfo"      /* "mem" lines in the log: to size MUPDF_STORE */
#define PROC_STATUS_FILE    "/proc/self/status"
#endif
#define EINK_SETTLE_MS      1500   /* a full refresh takes ~1 s: wait before suspend / power off */
#ifdef HOST
#define SUSPEND_PATH        "us/.suspend"      /* absent: the PC never suspends */
#else
#define SUSPEND_PATH        "/sys/power/state" /* VERIFY: "mem" sleeps until the power key */
#endif
#define SAVER_FILES         { "screensaver.png", "screensaver.jpg", "screensaver.jpeg" }   /* drive root */
#ifdef HOST
#define STOCK_SAVER_DIR     "stock-screensavers"   /* make run-sim copies them next to us/ */
#else
#define STOCK_SAVER_DIR     "/usr/share/screensavers"   /* Amazon's, from the backup (mkrootfs.sh) */
#endif

/* timing. COUNT_IDLE_MS, SAVER_IDLE_MS and KEY_REPEAT_MS/_NAV_MS can be set from the
 * command line: the e2e build (Makefile) shortens them. */
#define POLL_MS             1000   /* how often to check the USB cable */
#define USB_CHECK_MS        500    /* usb_online() reads sysfs at most this often */
#ifndef KEY_REPEAT_MS
#define KEY_REPEAT_MS       180    /* ignore repeats faster than this */
#endif
/* cpuboost.c: a key puts the CPU at full clock, this long without keys
 * lets the ondemand governor clock it down again. "" = never (PC builds). */
#define CPU_BOOST_MS        1000
/* The i.MX50's hardware DVFS of the core: rc.local turns it off; the
 * profile lines say what it reports (OTTIMIZZAZIONI.md, fifth measurement). */
#define DVFS_CORE_ENABLE    "/sys/devices/platform/mxc_dvfs_core.0/enable"
#ifdef HOST
#define CPUFREQ_DIR         ""
#else
#define CPUFREQ_DIR         "/sys/devices/system/cpu/cpu0/cpufreq"
#endif
#ifndef KEY_REPEAT_NAV_MS
#define KEY_REPEAT_NAV_MS   140    /* the same for the 5-way arrows: holding one moves
                                      through menus, lists and boards quicker; page
                                      keys keep KEY_REPEAT_MS */
#endif

/* e-ink: Lab126 eink_fb shim owns /dev/fb0 (linux/einkfb.h) */
#define FBIO_EINK_UPDATE_DISPLAY 0x46db
#define FX_UPDATE_PARTIAL   0
#define FX_UPDATE_FULL      1
#define FX_UPDATE_FAST      2      /* 1-bit: the driver posterizes the area first */
#define FBIO_EINK_UPDATE_DISPLAY_AREA 0x46dd
/* disp_update(): a change bigger than this share of the screen refreshes it
 * whole; a smaller one only its box, with the fast 1-bit waveform unless
 * more than UPDATE_GRAY_PCT of the box is gray (covers, pictures). */
#define UPDATE_AREA_MAX_PCT 60
#define UPDATE_GRAY_PCT     12

/* raw evdev key codes, verified on device with `lectio keys` */
#define K_UP                103
#define K_DOWN              108
#define K_LEFT              105
#define K_RIGHT             106
#define K_SELECT            194    /* 5-way centre */
#define K_NEXT              191    /* page forward (both sides) */
#define K_PREV              193    /* page back */
#define K_NEXT2             104    /* left-side next page (verified on device) */
#define K_PREV2             109    /* right-side previous page (verified on device) */
#define K_HOME              102
#define K_BACK              158
#define K_MENU              139
#define K_POWER             116
/* The power button is not an evdev key on these Kindles: the kernel sends a
 * uevent "online@/devices/virtual/misc/yoshibutton" for each press (verified on
 * a Kindle 4 NT, fw 4.1.3; stock powerd reads it the same way). input.c turns
 * it into K_POWER. */
#define POWER_UEVENT        "online@/devices/virtual/misc/yoshibutton"

/* paths */
#ifdef HOST
#define USERSTORE_MNT       "us"
#else
#define USERSTORE_MNT       "/mnt/us"
#endif
#define INPUT_DIR           "/dev/input"
#define USERSTORE_DEV       "/dev/mmcblk0p4"   /* exported whole to the PC (verified) */
#define USERSTORE_LOOP      "/dev/loop0"       /* the FAT starts 8 KiB into p4 (verified) */
#define USERSTORE_ATTACH    "losetup -o 8192 " USERSTORE_LOOP " " USERSTORE_DEV
#define USERSTORE_DETACH    "losetup -d " USERSTORE_LOOP
#define BOOKS_DIR           USERSTORE_MNT "/books"
#define STATE_DIR           USERSTORE_MNT "/.lectio"
#define LANG_FILE           STATE_DIR "/lang"   /* "it" = Italian; absent = English (lang.c) */
#define POS_FILE            STATE_DIR "/pos"      /* reading positions, most recent last */
#define SETTINGS_FILE       STATE_DIR "/settings"
#define CLOCK_FILE          STATE_DIR "/clock"     /* the last real time known (clock.h) */
#define TZ_FILE             STATE_DIR "/timezone"  /* POSIX TZ from the browser that set the clock */
#define NET_TIME_FILE       STATE_DIR "/net-time"  /* when the time last came from the network */
#define RTC_DEV             "/dev/rtc0"            /* the PMIC's RTC, read by the kernel at boot */
#define BOOKMARK_FILE       STATE_DIR "/bookmarks"
#define HIGHLIGHT_FILE      STATE_DIR "/highlights"  /* passages highlighted, per book */
#define HIGHLIGHT_MAX       64     /* per book */
#define CLIPPINGS_DIR       USERSTORE_MNT "/documents"   /* the Kindle's own place for the clippings */
#define CLIPPINGS_EN        "My Clippings.txt"
#define CLIPPINGS_IT        "I miei ritagli.txt"           /* what an Italian Kindle calls it */
#define FINISHED_FILE       STATE_DIR "/finished"
#define STATS_FILE          STATE_DIR "/stats"     /* reading speed */
#define SCREENSHOT_DIR      USERSTORE_MNT "/screenshots"
#define HIDDEN_FILES        { CLIPPINGS_EN, CLIPPINGS_IT, "You are Jailbroken.txt" }
#define PAGES_FILE          STATE_DIR "/pages"    /* page counts per chapter, per layout */
#define LIBRARY_INDEX       STATE_DIR "/library"  /* the last scan: Home at start without scanning */
#define PROFILE_FILE        STATE_DIR "/profile"  /* present: TIMED() lines in the log (lectio.h) */
#define COVER_DIR           STATE_DIR "/covers"
#define SUDOKU_SAVE         STATE_DIR "/sudoku"
#define CHECKERS_SAVE       { STATE_DIR "/checkers-vs", STATE_DIR "/checkers-2p" }
#define CHECKERS_MODE       STATE_DIR "/checkers-mode"
#define CHESS_SAVE          STATE_DIR "/chess"
#define MAX_BOOKS           512
#define SCAN_DEPTH          4      /* folder levels searched for books */

/* USB cable: first readable file starting with '1' means connected (verified) */
#define USB_ONLINE_PATHS    { "/sys/devices/platform/fsl-usb2-udc/connected", 0 }
/* Wi-Fi transfer (transfer.c, wifi.c, httpd.c; NOTES.md, Wi-Fi) */
#define WIFI_TXT            STATE_DIR "/wifi.txt"      /* ssid= and password=: chosen on the Kindle or written on a computer */
#define WIFI_SCRIPT         "/etc/wifi.sh"             /* rootfs/etc/wifi.sh: on, off, scan, time */
#define WIFI_STATE_FILE     "/tmp/wifi/state"          /* written by "wifi.sh on" */
#define WIFI_SCAN_FILE      "/tmp/wifi/scan"           /* written by "wifi.sh scan" */
#define WIFI_SCAN_MS        60000  /* wifi.sh scan gives up by itself before: driver 30 s, scan ~15 s */
#define WIFI_NETS_MAX       40     /* networks listed */
#define WIFI_LOG            STATE_DIR "/wifi-log.txt"  /* what wifi.sh did, the last time */
#ifdef HOST
#define WIFI_PORT           8080   /* LECTIO_WIFI_PORT overrides it; 0 = any free port */
#else
#define WIFI_PORT           80
#endif
#define WIFI_CONNECT_MS     120000 /* wifi.sh gives up by itself before: driver 30 s, network 60 s, DHCP 15 s */
#ifndef WIFI_IDLE_MS
#define WIFI_IDLE_MS        600000 /* no request and no key for this long: Wi-Fi off (battery) */
#endif
#define WIFI_POLL_MS        150    /* the transfer screen checks keys and the network this often */

#define USB_EXPORT_CMD      "insmod /lib/modules/g_file_storage.ko file=" USERSTORE_DEV " removable=1 stall=0"
#define USB_UNEXPORT_CMD    "rmmod g_file_storage"

#endif
