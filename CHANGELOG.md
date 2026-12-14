# Changelog

Newest first. Lectio 1.0 is the first version under the name Lectio; everything from
"minios — Unreleased" down is **minios** by ywtak (https://github.com/ywtak/minos), kept here
as written.

## Lectio 1.2 — 2026-12-14

Three themes for everything around the books, Codex the new default; Settings in tabs;
the clock set from the network at start; clippings in Italian; deep sleep to try.

<table>
  <tr>
    <td align="center"><img src="docs/screenshots/theme-codex.png" width="260" alt="Codex theme"><br><sub>Codex, the default</sub></td>
    <td align="center"><img src="docs/screenshots/theme-classic.png" width="260" alt="Classic theme"><br><sub>Classic</sub></td>
    <td align="center"><img src="docs/screenshots/theme-tactical.png" width="260" alt="Tactical theme"><br><sub>Tactical</sub></td>
  </tr>
</table>

Tested on the Kindle 4 NT: install through `DO_INSTALL`, the three themes, Settings with no
ghosting, the right time from the network after the first start. Deep sleep stays off by
default until it is tried (tests/README.md, check 14).

### Themes
- Settings → Theme, three of them. *Codex*, new and the default: Lectio's own look, a
  book's. Every text in Times; header titles in spaced small capitals between two fleurons
  (❦) over a double rule; the key hints as words in italic.
- Codex Home: a title page for the book you are reading (the cover in a ruled frame,
  *Now reading*, the title, *by* the author, a hairline progress bar) under the day, then
  an index with line icons, dotted leaders to how far you are and how many books there are.
- Codex lists, menus and Settings: a black bookmark ribbon marks the choice, which is set
  in italic; values in italic at the end of dotted leaders; popups and status screens are
  pages in a double rule; the tabs are small capitals, the open one underlined. Sleep
  screen with *Lectio logo*: a title page, LECTIO, a fleuron, *A library of your own*.
- *Classic*, the look Lectio has always had, made tidier: Home is a gray card with the cover
  of the book you are reading on the left and its title, author and progress on the right,
  then the entries as pills with icons, the chosen one black and as wide as the list; the key
  hints in gray pills, OK's black; a soft rule under the header; popups with a shadow; in the
  Library a book begun shows its percentage over a rounded bar, *Finished* in a pill; in
  Settings one line each with the value in a pill; the USB, Wi-Fi and covers screens in one
  gray card; the sleep screen with *Lectio logo* is a book in a black disc, Lectio and the
  book you are reading.
- Or *Tactical*, a new one in the style of a
  field device: a light header with a mark of two chevrons, the section's code on a black
  plate (LIB, DIR, SYS, NET, I/O), the title in spaced capitals, the time (once the clock is
  set) and the battery in cells; titles and key hints in spaced capitals, corners cut at 45
  degrees, hairlines between rows.
- Tactical Home: the cover of the book you are reading across the whole width, its top part,
  in the corners of a sight, with the day ("SUN 13 DEC") and the progress on black plates; a
  *Continue reading* card on it; a strip with how many books, how many begun and how many
  finished; the other entries as rows with a number and an icon. With no book: a grid of
  dots and a sight.
- Settings in four tabs, in all three themes: Text, Reader, Display, System; left and right
  change tab. In the Tactical theme each setting is one line with its value on the right;
  on the chosen one the value is in a white box, with an arrow when OK opens a list, and a
  panel under the lines says what the setting does.
- Tactical Library: the tabs in spaced capitals; a book begun shows its percentage over a
  gauge of five cells.
- Tactical sleep screen with *Lectio logo*: white on black, the mark, LECTIO, *Personal
  archive*, the book you are reading with how far you are, the battery and the key that
  wakes it.
- Everything around the books follows it: titles in roman in lists and menus, popups with a
  black title band, the USB, Wi-Fi, power-off and covers screens in the corners of a sight
  with their title on a plate, the end of a game on a plate.
- The book's pages and the game boards are the same in every theme.

### Deep sleep (to be tried on the Kindle)
- After each resume the CPU clock is set right again: by the i.MX50 kernel's source, a
  suspend leaves cpufreq believing the CPU is at 800 MHz while it runs at 160, and then it
  does not speed up for a page.
- After waking from deep sleep on Home, the menu lost its text at the first key. Amazon's
  kernel lost the floating-point registers Lectio held across the suspend (Home kept its
  text size in one); the suspend is now written by a child process that first makes the
  kernel save them.
- The log says what each suspend did: clock and battery before, seconds asleep, clock after.
  A suspend that never came back is reported at the next start, with how long until the
  restart. The kernel's messages of the last suspend are kept in `.lectio/suspend-dmesg.txt`.

### Clock
- The Kindle's clock is set by the Wi-Fi transfer page: the phone or computer that opens it
  sends its time and time zone (with the summer time rules of Europe and North America).
  Lectio sets the system clock and the battery-backed RTC, which the kernel reads at boot,
  and keeps the time and zone in `.lectio/clock` and `.lectio/timezone`. Before, the clock
  started in January 1970, and so did the dates of clippings and bookmarks.
- If the RTC loses the time, Lectio goes back at start to the last time it knew.
- Time from the network (Settings → System, on by default): at start, with a network saved
  for Wi-Fi transfer, Lectio connects in the background, asks an NTP server for the time
  (`pool.ntp.org`, then Cloudflare's), sets the clock and the RTC and switches Wi-Fi off
  again; Home works meanwhile. At most once a week, or whenever the clock is not real. With
  no time zone from a browser yet, Italian takes Rome's. Opening Wi-Fi transfer, the USB
  cable, deep sleep and switching off stop it. What it did: `.lectio/wifi-time-log.txt`.
  Tried on the Kindle.

### Bookmarks from the Kindle's own software
- `scripts/kindle_bookmarks.py` brings the bookmarks kept by Amazon's software in the
  clippings file ("Segnalibro Pos. 3120") into Lectio: it reads the text at that Kindle
  location in the book's MOBI, finds the same words in its EPUB and adds a bookmark there
  ("Kindle, pos. 3120"). Without `--write` it only shows what it would do; run again, it
  adds nothing twice.

### Highlights
- In Italian, highlights go into `documents/I miei ritagli.txt`, the file an Italian Kindle
  keeps, written the same way ("La tua evidenziazione al 34% | Aggiunto il domenica 3 luglio
  16 …"), so they join the clippings made before Lectio. In English they stay in
  `My Clippings.txt`. A new clippings file starts with a BOM, as the Kindle's.
- Bookmarks go into the clippings file too, as on a Kindle ("Il tuo segnalibro al 34%",
  "Your Bookmark at 34%"); removing one leaves its clipping, as for highlights.

## Lectio 1.1 — 2026-12-02

Books over Wi-Fi: Lectio connects the Kindle to your network and gives a web page, opened
with a PIN, to send, download and delete books from a phone or computer. Wi-Fi is on only
while that screen is open.

Tested on the Kindle 4 NT (the only unit Lectio has run on): install through `DO_INSTALL`,
network chosen on the Kindle and password typed on its keyboard, connection to a WPA2
network in about 3 s, PIN typed in a phone browser, a PDF sent and a book deleted from a
browser, library updated on leaving.

### Wi-Fi transfer (Home)
- **Choose the network on the Kindle**: the first time, or with Menu on the transfer screens,
  Lectio looks for the networks in range and lists them by signal. The password is typed on
  an on-screen keyboard (5-way, three pages of keys, hide or show with Menu) and saved in
  `.lectio/wifi.txt`, which can also be edited on a computer. Hidden networks are typed by
  name; WEP and company (802.1x) networks are listed as not supported.
- **The page**: the Kindle shows an address to open in a browser on the same network. It
  sends books to `books/` (several at once, with progress; chosen on a large area of the page,
  or dropped on it from a computer), lists them with their size, downloads them and deletes
  them; the Kindle shows each book that arrives or goes.
- **PIN**: the page stays closed until the 5-digit PIN shown on the Kindle is typed. The PIN
  is new each time; five wrong tries lock the page until OK on the Kindle gives a new PIN
  (which also signs out every browser). The page is plain HTTP: use it on your own network.
- **Off when not used**: Wi-Fi goes off with Back, the power key, the USB cable or after 10
  minutes without use, and the driver is unloaded. The library is updated on leaving.
- Connection problems are logged in `.lectio/wifi-log.txt` (the password never), with the
  whole wpa_supplicant output in `.lectio/wifi-debug.txt` after a failed association. Power
  save is off while associating: with it on, the Kindle 4 kept disconnecting.

### System
- Settings refresh the rows that change with the gray waveform: the fast 1-bit one left
  ghosts of the text while moving through them, in every theme.
- Amazon's Wi-Fi driver, firmware and wpa_supplicant are in the system image (copied from
  your backup by the build), loaded only while Wi-Fi is on.
- **Wi-Fi test**: an empty `lectio-flash/WIFI_TEST` and the network in `.lectio/wifi.txt`
  start one connection test in the background; the report is `lectio-flash/wifi-test.log`
  (NOTES.md, Wi-Fi).

### Docs and tests
- Screenshots made again with `scripts/screenshots.py` (the e2e build, the same Standard
  Ebooks books): Home and the book menu had changed; new pictures of the network list, the
  password keyboard, the transfer screen with its PIN and the web page.
- Unit tests for the web server (requests, uploads in pieces, PIN, cookie, lockout), the
  network list, `wifi.txt` and the keyboard; e2e sessions for choosing a network, typing the
  password, the PIN and a book sent and deleted over HTTP. `LECTIO_WIFI_SCAN`,
  `LECTIO_WIFI_FAIL`, `LECTIO_WIFI_PORT` and `LECTIO_WIFI_IP` drive the PC's pretend Wi-Fi.

## Lectio 1.0 — 2026-12-01

The first release of Lectio, renamed from minios. On first start the drive folders
`minios-flash` and `.minios` become `lectio-flash` and `.lectio`, with everything in them.
Screenshots of the interface in `docs/screenshots/`, made with public-domain books from
Standard Ebooks.

Tested on the Kindle 4 NT (the only unit Lectio has run on): install through `DO_INSTALL`,
keys, reading, page numbers, position after the sleep screen, power off and USB, USB drive
with a new book, language.

### Interface (after CrossPoint's RoundedRaff theme)
- **Home**: the book being read in a large cover tile with its progress; Continue reading,
  Library, Folders, Games, Settings; key hints for the Kindle's keys.
- **Library**: Recent / Title / Author tabs, reversible order, list or covers, letter and
  author groups, a progress bar on every started book, "finished" marks.
- **Book options**: information, mark as finished, remove from recents, delete.
- **Folders**, **Settings** as lists; rounded popups; status screens for USB, power off and
  preparing covers (with a progress bar).
- **Italian and English** (Settings → Language).

### Reader
- Book menu: contents, go to %, bookmarks, time left, text, night mode, status bar,
  screenshot.
- Text: font size, typeface, alignment, margins (narrow lines text up with the cover), line
  spacing, the book's own style. Positions survive every change.
- Status bar with chapter, page / total (counted while you read) and percentage, and the
  time left at your measured reading speed.
- 5-way left/right jump between chapters.
- Night mode, readable on e-ink (bolder strokes, a full refresh per page).
- MOBI, FB2 and TXT open directly.
- EPUB covers come from the book's metadata (EPUB 3 `cover-image` or EPUB 2 `meta name="cover"`),
  so books whose first page is a title page still show their real cover.

### System
- Sleep screen: the book's cover while reading, Amazon's own pictures elsewhere (copied from
  your backup by the build).
- Deep sleep is off by default: resuming without Amazon's powerd hung the Kindle 4.
  The panel is now left to finish before suspend or power off.
- The Kindle 4's power key (a kernel uevent, not an input key) works.
- `make run-sim`: an SDL simulator; builds on macOS.

### Notes, highlights and folders (after CrossPoint)
- **Notes and links** in the book menu: the 5-way picks a link on the page, OK follows it
  (a footnote, the contents of a book), Back comes back to the page left.
- **Highlights**: "Highlight" in the book menu chooses a passage word by word; it stays on the
  page in light gray (found again by its text after a change of font) and is added to
  `documents/My Clippings.txt` in the Kindle's own format. "Highlights" lists them, to go to
  one or remove it.
- **Folders as a file explorer**: also folders without books and files that are not books,
  with format and size; Menu deletes a file, or a folder with what it holds (its books leave
  the library). `lectio-flash` and `.lectio` cannot be deleted; the list says "Protected
  folder" under them.

### Faster
- Page numbers are counted only after a pause of 0.6 s without keys, so a quick page turn
  never waits for a whole chapter to be laid out.
- The reading position is written every 10 pages or every minute, and always when the book
  closes, before the screensaver and before USB mode, instead of on every page turn (each
  write rewrote the positions file on the FAT with an fsync). A crash loses at most those
  pages.
- The log file stays open between lines and is closed before the drive is unmounted.
- The library sorts and groups the books only when the tab, the order or the books change,
  not on every key; Home no longer re-reads the positions file on every key.
- The USB cable is read from sysfs at most every 500 ms.
- Moving the selection in Home, the Library, Folders and Settings refreshes only what changed
  (`disp_update`, `refresh.c`): list rows and the Home menu with the fast 1-bit waveform, the
  cover grid with the gray one on just the two covers; changing tab or page still refreshes
  the whole screen.
- The reader keeps three pages ready (previous, current, next): going back is as quick as
  going forward. Standard and broad margins change without reopening the book.
- Back from a book, only the reading progress is read again (one pass over each file), not
  the whole drive; the cover grid keeps its covers in memory; the full-size cover of the
  screensaver, power-off screen and Home is saved once and reused.
- Page turns that queue up while the panel is busy are taken together: one refresh, on the
  last page. The repeat filter now uses the time a key was pressed, not read.
- At start Home shows at once from `.lectio/library` (the last scan); the drive is checked
  right after and the screen redrawn only if the books changed.
- Back on "Preparing covers" ("Later") stops after the book in progress; the other books
  show their file name until the next scan (start or USB) makes their covers.
- MuPDF's cache is 64 MB (was 32): on the Kindle about 190 MB stay free with a PDF open.
- "slow turn" in the log no longer counts the time spent in the book menu.
- The log has "mem" lines (at start, opening and closing a book): free memory, Lectio's use
  and peak, to choose the size of MuPDF's cache on the device. `file_read` reads to the end
  of a file whatever size it reports (files in /proc say they are empty).
- A scan takes titles and authors from the library index for unchanged files instead of
  opening every cover; covers missing from the cache are made again when the grid needs them.
- Only the rows that changed are written to the framebuffer; night mode runs in one pass.
- Interface text reuses one MuPDF pixmap and cuts long titles by halving; the screen is
  inverted to fb0 four pixels at a time; Lectio's own code is built with -O2.
- Holding a 5-way arrow moves through menus, lists and game boards quicker: arrows repeat
  every 140 ms (`KEY_REPEAT_NAV_MS`), page keys keep 180 ms.
- Page turns, the cover grid and opening a book are 4–6 times quicker: rc.local no longer
  turns on the i.MX50's hardware DVFS of the core, which kept the CPU at 160 MHz through
  every refresh (a page cost ~125 ms of copy and driver time, now ~20 ms). The ondemand
  governor still clocks it down when idle, and a key puts the CPU at full clock for a second
  (`cpuboost.c`).
- With an empty `.lectio/profile` on the drive the log gets "time" lines for the slow steps
  (page rendering, page counting, saving the position, refresh, scan, sorting, cover grid,
  covers), to measure on the Kindle; without it nothing is written.

### Fixed
- `flash.sh` refuses any raw eMMC write outside the diags kernel slot (u-boot, idme data,
  waveform, Amazon's kernel) until `RECOVERY_VERIFIED=1` in `layout.env`; NOTES.md described
  this gate but the script did not have it.
- Deleting a book left its cover in the cache.
- An empty library showed only half of its message; it now says in two lines to copy EPUB,
  MOBI, FB2, TXT or PDF books onto the drive.
- The Lectio logo sleep screen said "Press power to wake" also without deep sleep, when any
  key wakes it; and its line is centred on the translated text.
- INSTALL.md: build from `main` (the `v1.x` tags are minios releases), Kindle 4 and 5th gen
  both described, and the first start and daily use as Lectio has them (Home, book options,
  games from Home, battery in the header, any key ends the sleep screen).

### Tests
- A complete test structure in `tests/` (see `tests/README.md`): unit tests for every rule
  that needs no MuPDF (`make test`), performance tests of the hot paths (`make perf`) and
  end-to-end sessions in the PC simulator and the headless SDL simulator with reference
  screenshots (`make e2e`); `make test-all` runs them all.
- The rules moved out of the MuPDF code so they build alone: `libmeta.c` (library),
  `bookcalc.c` (page numbers, percentages, time left, page counts, bookmarks), `draw.c`
  (shapes, night mode), `keys.c` (key codes, repeat filter); `lang.c` no longer needs MuPDF.
- `make host` and the simulator can be driven by tests (`LECTIO_E2E`, `LECTIO_FRAMES`,
  `LECTIO_SIM_KEYS`, `LECTIO_SIM_SHOT`); the Kindle build does not use them.

## minios — Unreleased

### Docs
- New README:
  - Screenshots of every screen, made with the PC build, in `docs/screenshots/`.
  - A seven-step install overview that links into INSTALL.md.
  - A section on other devices: what would port, and how.
  - A risks table.
- INSTALL.md now builds `v1.3-chess` by default, explains waking from sleep and mentions Chess, and links to the risks.

## v1.3-chess — 2026-10-28

### Added
- **Chess** (Menu → Games → Chess) against the Kindle. Pick its strength by Elo: 400, 600, 800, 1000, 1200 (default), 1400, 1600, 1800 or 2000.
  - The Elo numbers are approximate. Lower levels search less deeply, sometimes play a random move and judge positions less precisely. The table is `CHESS_*` in `config.h`.
  - The Kindle thinks for at most 3 s a move (`CHESS_AI_MS`). The search depth and time of each move go to `.minios/log.txt`.
  - All the rules: castling, en passant, promotion, check, checkmate, stalemate, the 50-move rule and insufficient material.
  - Play as White or Black (the board flips), undo, and dots on the legal targets. The Kindle's last move is marked.
  - Saved after every move to `.minios/chess`.
  - Pieces are drawn with the chess symbols built into MuPDF, so no font files are needed.
- `CHANGELOG.md` (this file).

### Changed
- **Idle power.** The screensaver now suspends the Kindle to RAM, as the stock firmware does, instead of waking the CPU every second. Press power to wake it.
  - If the kernel refuses to suspend, minios logs why and falls back to the old behaviour.
  - Look for `suspend: resumed` or the error in `.minios/log.txt`.
- At boot, `rc.local` sets the CPU clock to scale down when idle (cpufreq `ondemand` and i.MX DVFS), when the kernel supports it.

### Known limits
- Pawns always promote to a queen.
- Three repeated positions are not a draw. The 50-move rule still ends endless games.
- Suspend is not yet verified on hardware: see `NOTES.md`, "USB and power".
- Plugging in USB may not wake the Kindle by itself. Press power, and USB mode starts.

## v1.2-games — 2026-10-25

### Added
- Menu on the library opens Games.
- **Sudoku**: Easy, Medium or Hard. Puzzles are generated with a unique solution. Includes a timer, and the game is saved on the drive.
- **Checkers**: against the Kindle (Easy, Normal or Hard) or two players. Includes undo, and the game is saved on the drive.

## v1.1-battery — 2026-10-25

### Added
- Battery icon and percentage in the library header. Press up from the top row to select it, then centre to see the time left at the current drain.

## v1.0-bare — 2026-10-25

### Added
- Library grid with covers.
- EPUB/PDF reader. Your position is saved on every page.
- USB drive mode for copying books.
- Screensaver after one idle minute, using `screensaver.png` or `.jpg` from the drive root.
- Power off.
