<h1 align="center">Lectio</h1>

<p align="center">
  <b>A small, calm operating system for the non-touch Kindle 4.</b><br>
  It starts on your books. No store, no sync, no ads.
</p>

<p align="center">
  <img alt="Device" src="https://img.shields.io/badge/device-Kindle%204-black">
  <img alt="Firmware" src="https://img.shields.io/badge/firmware-4.1.x-blue">
  <a href="LICENSE"><img alt="License" src="https://img.shields.io/badge/license-GPL--2.0-green"></a>
</p>

> [!WARNING]
> Installing Lectio **replaces the Kindle's system software**. It can leave your Kindle unusable.
> Read **[Risks](#risks)** and **[INSTALL.md](INSTALL.md)** before you start, and keep the full backup safe.

Lectio began as a fork of **[minios](https://github.com/ywtak/minos)** by ywtak and has grown into its own
project: a new interface, a richer reader, Italian and English, and a simulator for the Mac or PC.
See **[Credits](#credits)**.

<p align="center">
  <img src="docs/screenshots/themes-home.png" width="820" alt="Home in the three themes: Codex, Classic and Tactical">
  <br><sub>Home in the three themes: <b>Codex</b> (the default), <b>Classic</b> and <b>Tactical</b></sub>
</p>

---

## What you get

| | |
|---|---|
| 🏠 **Home** | The book you are reading with its cover, author and progress; then Continue reading, Library, Folders, Wi-Fi transfer, Games, Settings, each with its icon. |
| 📚 **Library** | Recent, Title and Author tabs, list or covers, letter and author groups, a progress bar on every book you started. |
| 📖 **Reader** | EPUB, MOBI, FB2 and TXT reflowed; PDF fitted to the screen. Powered by [MuPDF](https://mupdf.com). |
| ✍️ **Text** | Font size, typeface, alignment, margins, line spacing, the book's own style on or off. |
| 🧭 **Navigation** | Contents, go to %, bookmarks (also written to the clippings file, as on a Kindle), next and previous chapter on the 5-way. Notes and links: follow a footnote and come back with Back. |
| 🖍️ **Highlights** | Choose a passage word by word; it stays highlighted in gray and goes into `documents/My Clippings.txt` (`I miei ritagli.txt` in Italian), as on a Kindle. |
| 📁 **Folders** | Every file on the drive, with its size; delete files and folders (never `lectio-flash`, which holds the backup). |
| ⏱️ **Status bar** | Chapter, page / total, percentage, and the time left at your own reading speed. |
| 🌙 **Night mode** | White on black, tuned to stay readable on e-ink. |
| 🎨 **Themes** | Three looks for everything around the books, chosen in Settings: *Codex*, the default, *Classic* and *Tactical*. See **[Themes](#themes)**. |
| 🛌 **Sleep screen** | The cover of the book you are reading, the Kindle's own sleep pictures, a picture of your own, or the Lectio logo drawn in the theme you use, with the book you are reading. |
| 🔌 **USB drive** | Plug into any computer and copy books on. |
| 📶 **Wi-Fi transfer** | Choose your network on the Kindle and type its password on the on-screen keyboard, then open the address it shows in a browser on your phone or computer and type the PIN on the Kindle's screen: send books (choose them or drop them on the page), download them, delete them. Wi-Fi is on only on that screen, and for a few seconds at start to set the clock from the network (once a week; Settings → System). |
| 🎮 **Games** | Sudoku, Checkers, and Chess with its strength set by Elo. |
| 🕰️ **Clock** | Set at start from the network saved for Wi-Fi transfer (NTP, at most once a week, Settings → System → Time from the network), or by the browser that opens the transfer page. Kept by the battery-backed clock through power off. |
| 🌍 **Languages** | English and Italian. |

Everything Lectio keeps (positions, bookmarks, settings, covers, a log) lives on the USB drive in a `.lectio`
folder, so you can see it and back it up from your computer.

## Screenshots

<table>
  <tr>
    <td align="center"><img src="docs/screenshots/home.png" width="200" alt="Home"><br><sub>Home</sub></td>
    <td align="center"><img src="docs/screenshots/library-covers.png" width="200" alt="Library as covers"><br><sub>Library, covers</sub></td>
    <td align="center"><img src="docs/screenshots/library-authors.png" width="200" alt="Library grouped by author"><br><sub>Library, by author</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/screenshots/book-options.png" width="200" alt="Options of a book"><br><sub>Options of a book</sub></td>
    <td align="center"><img src="docs/screenshots/reader.png" width="200" alt="Reading with the status bar"><br><sub>Reading, status bar</sub></td>
    <td align="center"><img src="docs/screenshots/book-menu.png" width="200" alt="Book menu"><br><sub>Book menu</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/screenshots/text.png" width="200" alt="Text settings"><br><sub>Text</sub></td>
    <td align="center"><img src="docs/screenshots/contents.png" width="200" alt="Contents"><br><sub>Contents</sub></td>
    <td align="center"><img src="docs/screenshots/night.png" width="200" alt="Night mode"><br><sub>Night mode</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/screenshots/settings.png" width="200" alt="Settings"><br><sub>Settings</sub></td>
    <td align="center"><img src="docs/screenshots/usb.png" width="200" alt="USB drive"><br><sub>USB drive</sub></td>
    <td align="center"><img src="docs/screenshots/sleep.png" width="200" alt="Sleep screen"><br><sub>Sleep screen</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/screenshots/wifi-networks.png" width="200" alt="Wi-Fi networks in range"><br><sub>Wi-Fi, choose a network</sub></td>
    <td align="center"><img src="docs/screenshots/wifi-keyboard.png" width="200" alt="Password on the on-screen keyboard"><br><sub>Wi-Fi, the password</sub></td>
    <td align="center"><img src="docs/screenshots/wifi-pin.png" width="200" alt="Wi-Fi transfer with the address and the PIN"><br><sub>Wi-Fi transfer, address and PIN</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/screenshots/wifi-page-pin.png" width="200" alt="The web page asks for the PIN"><br><sub>In the browser: the PIN</sub></td>
    <td align="center"><img src="docs/screenshots/wifi-page.png" width="200" alt="The web page to send books"><br><sub>In the browser: send books</sub></td>
    <td></td>
  </tr>
</table>

<sub>Made with the PC build, which draws exactly what the Kindle draws: `scripts/screenshots.py`
makes them all again, the pictures of the themes side by side included (the browser pictures
with `--serve`). The books are public-domain editions
from [Standard Ebooks](https://standardebooks.org); the Wi-Fi networks and the address are made up.</sub>

## Themes

Settings → Display → Theme. The theme changes everything around the books: Home, the Library,
Settings, menus, the USB and Wi-Fi screens and the Lectio logo on the sleep screen. The pages of
the books and the game boards stay the same. Settings are in four tabs in every theme.

**Codex**, the default: Lectio's own look, a book's. Every text in Times; Home is a title page,
the cover in a ruled frame and an index with dotted leaders to how far you are; a black bookmark
ribbon marks the choice, set in italic; menus and panels are pages in a double rule.

<p align="center"><img src="docs/screenshots/theme-codex.png" width="820" alt="Codex theme: Home, Library, Settings, sleep screen"></p>

**Classic**, rounded and calm: Home is a gray card with the cover and the book you are reading,
then pills with icons; rounded progress bars in the Library; in Settings each value in a pill;
popups with a shadow.

<p align="center"><img src="docs/screenshots/theme-classic.png" width="820" alt="Classic theme: Home, Library, Settings, sleep screen"></p>

**Tactical**, a field device: a header with the section's code and the time, spaced capitals,
corners cut at 45 degrees; the cover across Home in the corners of a sight, with the day; gauges
in cells; under Settings a note on what each setting does.

<p align="center"><img src="docs/screenshots/theme-tactical.png" width="820" alt="Tactical theme: Home, Library, Settings, sleep screen"></p>

---

## Using it

| Where | Key | Does |
|---|---|---|
| **Home** | 5-way up/down, centre | Choose and open. |
| | Menu | Settings. |
| **Library** | Up/down, page keys | Move through the books. |
| | Left/right | Change tab (Recent, Title, Author). Up from the first row selects the tabs; centre there reverses the order. |
| | Menu | Options of the book: information, mark as finished, remove from recents, delete. |
| | Back | Title and Author: group by letter or author. Otherwise back to Home. |
| **Settings** | Left/right | Change tab: Text, Reader, Display, System. |
| | Up/down, centre | Choose a setting and change it. |
| **Book** | Page keys, up/down | Turn pages. |
| | Left/right | Previous / next chapter (a setting turns them into page keys). |
| | Menu | Book menu: contents, go to %, bookmarks, time left, text, night mode, status bar, screenshot. |
| | Back / Home | Back to where you opened it / to Home. |
| **Anywhere** | Power | Switch off. Press again to start. |

**Your own sleep picture:** put `screensaver.png` or `screensaver.jpg` in the root of the Kindle drive and
choose *Own picture* in Settings.

---

## Install

Lectio installs the way minios does: jailbreak, USBNetwork, a full backup of the Kindle, build, install.
The whole journey is in **[INSTALL.md](INSTALL.md)**.

There are no prebuilt downloads. A Lectio system image contains Amazon's kernel modules and sleep pictures,
which the build copies out of **your own** Kindle's backup, so everyone builds their own. Please don't share
built images.

**Updating:** copy `dist/lectio/` into `lectio-flash/` on the Kindle drive, add an empty `DO_INSTALL` file,
eject and unplug. **Back to Amazon's software:** put the restore images in `lectio-flash/backup/`, add an
empty `DO_RESTORE`, eject and unplug.

Coming from minios? Install Lectio over it the usual way (copy into `minios-flash/` with `DO_INSTALL`). On
its first start Lectio renames `minios-flash` and `.minios` to `lectio-flash` and `.lectio`, keeping your
positions, settings and restore images.

---

## Devices

| Device | Status |
|---|---|
| **Kindle 4** (2011, silver, serial `B00E…`) | ✅ Used every day on one unit (firmware 4.1.3). |
| **Kindle 5th gen** (2012, black, serial `9023…`) | ⚠️ Not tested with Lectio. minios was written for it and reports the same disk layout and keys; the layout check in INSTALL.md step 4.4 stops before anything is written if yours differs. |
| **Kindle Touch, Paperwhite and later** | ❌ Touch-only, firmware 5.x, other display and disk layout. |
| **Kindle Keyboard and older** | ❌ Different chip, display and disk layout. |

Device facts and how they were verified are in [NOTES.md](NOTES.md).

---

## Risks

| Risk | What it means |
|---|---|
| **Bricking** | Installing overwrites the Kindle's system partition. If Lectio then fails to start *and* the USB drive does not appear, getting back needs the chip's USB recovery mode. On the Kindle 4 it opens without opening the case (5-way Down + Power, NOTES.md), but writing an image back through it has not been tried yet. |
| **Losing the backup** | The full backup is the **only** way back to Amazon's software, and it belongs to your Kindle. Keep two copies, one outside your computer. |
| **No Amazon features** | No store, Whispersync, Kindle-format (AZW/KFX) or DRM-protected books. DRM-free EPUB, MOBI, FB2, TXT and PDF work. |
| **Deep sleep** | Off by default: resuming from suspend without Amazon's power daemon hung the Kindle 4. The sleep screen still shows; the battery lasts days rather than weeks. The log records each suspend and resume. |
| **Wi-Fi transfer** | The page asks for the 5-digit PIN shown on the Kindle (a new one each time; five wrong tries lock it until OK gives another). The page is plain HTTP, so on an open or shared network someone listening could still read the PIN and the books on their way. Use it on your home network, and leave the screen when you are done (it also switches off after 10 minutes without use). The network password is kept in plain text in `.lectio/wifi.txt` on the drive. |
| **Warranty** | Jailbreaking and replacing the system software is outside what Amazon supports. |

**You install Lectio at your own risk.** The software comes with no warranty (see [LICENSE](LICENSE)).

---

## For developers

```sh
make run-sim              # Lectio in a window (SDL2); books go in sim/us/books
make host test            # terminal build of the UI + unit tests
make lectio               # static ARM binary
make release BACKUP=...   # the install folder, dist/lectio/
```

It builds on Linux, WSL and macOS (Apple Silicon: zig 0.13 for macOS in `tools/zig`, Homebrew `genext2fs`,
`e2fsprogs` and `sdl2`). The code is plain C on MuPDF: the screens in `src/browse.c`, the reader in
`src/reader.c`, drawing in `src/gfx.c`, the Kindle backend in `src/eink.c`, `src/input.c` and `src/usb.c`,
every number in `config.h`.

---

## Credits

Lectio is a derivative of **[minios](https://github.com/ywtak/minos)** by **ywtak**, released under the
GNU General Public License v2. minios provided the foundation Lectio still stands on: running as PID 1 on
Amazon's kernel, the e-ink, key and USB backends, the installer and restore scripts, the eMMC layout work,
the reader core and the games. Thank you.

Lectio's interface follows the **RoundedRaff** theme by bunsoootchi for
**[CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader)**, which also inspired many of
its reading features. No CrossPoint code is used.

Lectio uses **[MuPDF](https://mupdf.com)** by Artifex Software (AGPL-3.0) for documents and text, and
**[BusyBox](https://busybox.net)** (GPL-2.0) on the device. The Kindle 4 jailbreak and USBNetwork come from
the MobileRead community (NiLuJe, yifanlu and others).

See [NOTICE](NOTICE) and [CHANGELOG.md](CHANGELOG.md) for what changed from minios.

## License

GPL-2.0, as minios. See [LICENSE](LICENSE).
