#!/usr/bin/env python3
"""The screenshots of README.md (docs/screenshots/), made again with the e2e build.

    make build/lectio-e2e
    python3 -I scripts/screenshots.py BOOKS [NAME...]

BOOKS is a folder with the eight public-domain EPUBs of Standard Ebooks the
pictures show (standardebooks.org, file names as downloaded):
    jane-austen_pride-and-prejudice.epub          herman-melville_moby-dick.epub
    mary-shelley_frankenstein.epub                bram-stoker_dracula.epub
    lewis-carroll_alices-adventures-in-wonderland_john-tenniel.epub
    arthur-conan-doyle_the-adventures-of-sherlock-holmes.epub
    oscar-wilde_the-picture-of-dorian-gray.epub   h-g-wells_the-time-machine.epub
NAME: only these pictures (home, library, wifi-pin...); all of them without.
The pictures of the themes side by side (themes-home, theme-codex, theme-classic,
theme-tactical) are made at the end from the pictures in the folder.
--serve: also keep the Wi-Fi page up until Enter, for the pictures of the web
page (wifi-page-pin.png, wifi-page.png): http://127.0.0.1/ in a browser at
375x812, the top 750x1000 pixels at 2x, in gray. The Wi-Fi pictures need port
80 free on the PC.

The pictures come from two sessions, each on a drive of its own in a temporary folder:
the books, a battery at 85 %, three books started and one finished. The Wi-Fi
screens use the PC's pretend Wi-Fi (src/wifi.c, HOST) with a fixed list of
networks; the PIN is random, so wifi-pin is the only picture that changes from
one run to the next. Nothing is read from a real Kindle or a real network.
"""

import os
import shutil
import sys
import tempfile
import zlib
import struct

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, "tests", "e2e"))
import run_e2e as E                            # noqa: E402  the Session driver

OUT = os.environ.get("LECTIO_SHOTS_OUT") or os.path.join(ROOT, "docs", "screenshots")

PRIDE = "books/jane-austen_pride-and-prejudice.epub"
MOBY = "books/herman-melville_moby-dick.epub"
FRANK = "books/mary-shelley_frankenstein.epub"
DRACULA = "books/bram-stoker_dracula.epub"
# never opened, newest file first in "Recent"
UNREAD = ["books/lewis-carroll_alices-adventures-in-wonderland_john-tenniel.epub",
          DRACULA,
          "books/arthur-conan-doyle_the-adventures-of-sherlock-holmes.epub",
          "books/oscar-wilde_the-picture-of-dorian-gray.epub",
          "books/h-g-wells_the-time-machine.epub"]
BOOKS = [PRIDE, MOBY, FRANK] + UNREAD
CHAPTER = 20                                   # Pride and Prejudice, chapter XIX (after title and imprint)

NETWORKS = """wlan0     Scan completed :
          Cell 01 - Address: 4C:BA:7D:38:87:E5
                    ESSID:"Home"
                    Frequency:2.422 GHz (Channel 3)
                    Signal level=-52 dBm
                    Encryption key:on
                    IE: IEEE 802.11i/WPA2 Version 1
                        Authentication Suites (1) : PSK
          Cell 02 - Address: 11:22:33:44:55:01
                    ESSID:"Neighbours 2.4G"
                    Frequency:2.437 GHz (Channel 6)
                    Signal level=-67 dBm
                    Encryption key:on
                    IE: WPA Version 1
                        Authentication Suites (1) : PSK
          Cell 03 - Address: 11:22:33:44:55:02
                    ESSID:"Library guest"
                    Frequency:2.462 GHz (Channel 11)
                    Signal level=-74 dBm
                    Encryption key:off
          Cell 04 - Address: 11:22:33:44:55:03
                    ESSID:"Office"
                    Frequency:2.412 GHz (Channel 1)
                    Signal level=-81 dBm
                    Encryption key:on
                    IE: IEEE 802.11i/WPA2 Version 1
                        Authentication Suites (1) : 802.1x
"""


def write_png(path, pixels):
    """An 8-bit grayscale PNG of a 600x800 screen."""
    raw = b"".join(b"\0" + pixels[y * E.W:(y + 1) * E.W] for y in range(E.H))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", E.W, E.H, 8, 0, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


# Pictures made of others, side by side, each screen in a dark frame like the
# Kindle's: the same Home in the three themes, then four screens of each theme.
COMPOSITIONS = [
    ("themes-home", ["home", "classic-home", "tactical-home"]),
    ("theme-codex", ["home", "library", "settings", "codex-sleep"]),
    ("theme-classic", ["classic-home", "classic-library", "classic-settings", "classic-sleep"]),
    ("theme-tactical", ["tactical-home", "tactical-library", "tactical-settings", "tactical-sleep"]),
]
BG, BEZEL, EDGE = 241, 52, 30                  # the page, the frame, its outline
PAD, BORDER, RADIUS, GAP, MARGIN = 28, 2, 34, 40, 48


def read_png(path):
    """The pixels of a picture write_png made (8-bit gray, no filters)."""
    with open(path, "rb") as f:
        data = f.read()
    pos, idat = 8, b""
    while pos < len(data):
        n = struct.unpack(">I", data[pos:pos + 4])[0]
        kind = data[pos + 4:pos + 8]
        if kind == b"IDAT":
            idat += data[pos + 8:pos + 8 + n]
        pos += 12 + n
    raw = zlib.decompress(idat)
    return b"".join(raw[y * (E.W + 1) + 1:(y + 1) * (E.W + 1)] for y in range(E.H))


def rounded(rows, x, y, w, h, r, gray):
    """A filled box with round corners into rows (bytearrays)."""
    for i in range(h):
        dy = r - i if i < r else i - (h - r - 1) if i >= h - r else 0
        dx = 0
        if dy > 0:
            while dx < r and (r - dx) ** 2 + dy ** 2 > r * r:
                dx += 1
        rows[y + i][x + dx:x + w - dx] = bytes([gray]) * (w - 2 * dx)


def compose(path, screens):
    """Screens side by side on a light page, each in a dark rounded frame."""
    fw, fh = E.W + 2 * PAD, E.H + 2 * PAD
    width = 2 * MARGIN + len(screens) * fw + (len(screens) - 1) * GAP
    height = 2 * MARGIN + fh
    rows = [bytearray([BG]) * width for _ in range(height)]
    for k, px in enumerate(screens):
        x, y = MARGIN + k * (fw + GAP), MARGIN
        rounded(rows, x, y, fw, fh, RADIUS, EDGE)
        rounded(rows, x + BORDER, y + BORDER, fw - 2 * BORDER, fh - 2 * BORDER, RADIUS - BORDER, BEZEL)
        for r in range(E.H):
            rows[y + PAD + r][x + PAD:x + PAD + E.W] = px[r * E.W:(r + 1) * E.W]
    raw = b"".join(b"\0" + bytes(r) for r in rows)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def drive(books_dir, wifi=None):
    """A folder with the drive ("us") ready, for Session(reuse=...)."""
    d = tempfile.mkdtemp(prefix="lectio-shots-")
    us = os.path.join(d, "us")
    for sub in ("books", ".lectio", ".battery"):
        os.makedirs(os.path.join(us, sub))
    t = 1_700_000_000
    for i, rel in enumerate(reversed(BOOKS)):  # the older the further down "Recent"
        dst = os.path.join(us, rel)
        shutil.copyfile(os.path.join(books_dir, os.path.basename(rel)), dst)
        os.utime(dst, (t + i * 100, t + i * 100))
    with open(os.path.join(us, ".battery", "battery_capacity"), "w") as f:
        f.write("85\n")
    with open(os.path.join(us, ".lectio", "pos"), "w") as f:   # the most recent last
        f.write("%s\t3\t0\t0.8\t80\t\n" % FRANK)
        f.write("%s\t15\t0\t0.12\t12\t\n" % MOBY)
        f.write("%s\t%d\t0\t0\t0\t\n" % (PRIDE, CHAPTER))
    with open(os.path.join(us, ".lectio", "finished"), "w") as f:
        f.write("%s\t1\n" % DRACULA)
    if wifi is not None:
        with open(os.path.join(us, ".lectio", "wifi.txt"), "w") as f:
            f.write(wifi)
    with open(os.path.join(d, "scan.txt"), "w") as f:
        f.write(NETWORKS)
    return d


def type_keys(text):
    """The 5-way presses that type text (lowercase and digits) from the q, without OK."""
    keys = E.osk_keys(text)
    row, col = next((r, l.index(text[-1])) for r, l in enumerate(E.OSK_ROWS) if text[-1] in l)
    return keys[:-(4 - row + 4 - col // 2 + 1)]


class Shots:
    def __init__(self, books_dir, only):
        self.books, self.only, self.made = books_dir, set(only), []

    def want(self, *names):
        return not self.only or bool(self.only & set(names))

    def session(self, wifi=None, env=None, prepare=None):
        d = drive(self.books, wifi)
        if prepare:                            # .lectio/settings to start with
            with open(os.path.join(d, "us", ".lectio", "settings"), "w") as f:
                f.write(prepare)
        env = dict({"LECTIO_WIFI_PORT": "0", "LECTIO_WIFI_SCAN": "scan.txt"}, **(env or {}))
        return E.Session(reuse=d, env=env)

    def save(self, s, name, frame=-1):
        if self.only and name not in self.only:
            return
        write_png(os.path.join(OUT, name + ".png"), s.frame(frame)[0])
        self.made.append(name)

    @staticmethod
    def done(s):
        s.cleanup()


def main():
    if len(sys.argv) < 2 or not os.path.isdir(sys.argv[1]):
        sys.exit(__doc__)
    if not os.path.exists(E.HOST_BIN):
        sys.exit("make build/lectio-e2e first")
    serve = "--serve" in sys.argv
    sh = Shots(sys.argv[1], [a for a in sys.argv[2:] if a != "--serve"])

    # the reader first, so that the library shows how far it got
    if sh.want("preparing-covers", "reader", "book-menu", "contents", "text", "night", "sleep", "home",
               "library", "book-options", "library-authors", "settings", "library-covers", "usb"):
        s = sh.session()
        frames = s.frame_list()                # the first start: the covers being made
        mid = [i for i, n in enumerate(frames) if n.endswith("-area.pgm")]
        if mid:
            sh.save(s, "preparing-covers", mid[len(mid) // 2])
        s.press("e")                           # Continue reading: chapter XIX
        s.press("n" * 5)
        sh.save(s, "reader")
        s.press("m")
        sh.save(s, "book-menu")
        s.press("e")                           # Contents
        sh.save(s, "contents")
        s.press("b")
        s.press("m" + "s" * 4 + "e")           # Text
        sh.save(s, "text")
        s.press("b")
        s.press("m" + "s" * 5 + "e")           # Night mode on
        sh.save(s, "night")
        s.press("m" + "s" * 5 + "e")           # and off
        start = s.mark()                       # the sleep screen: the book's cover
        s.wait_line(lambda l: l == "[refresh full]", start=start, timeout=E.SAVER_IDLE_S + 10)
        sh.save(s, "sleep")
        s.press("w")                           # wakes it
        s.press("b")                           # Home
        sh.save(s, "home")
        s.press("se")                          # Library
        sh.save(s, "library")
        s.press("m")                           # the options of Pride and Prejudice
        sh.save(s, "book-options")
        s.press("b")
        s.press("h")
        s.press("s" * 5 + "e")                 # Settings
        sh.save(s, "settings")
        s.press("dd" + "sse" + "se")           # Display tab, Library view: Covers
        s.press("h")
        s.press("se")                          # Library, as covers
        sh.save(s, "library-covers")
        s.press("wdd" + "s" + "b")             # the Author tab, grouped by author
        sh.save(s, "library-authors")
        open(os.path.join(s.dir, "usb_plugged"), "w").close()
        start = s.mark()
        s.wait_line(lambda l: l == "[usb export]", start=start)
        sh.save(s, "usb")
        start = s.mark()
        os.remove(os.path.join(s.dir, "usb_plugged"))
        s.wait_line(lambda l: l == "[usb unexport]", start=start)
        s.wait_idle()
        sh.done(s)

    # Wi-Fi transfer: no network saved yet, so the list of the networks in range
    if sh.want("wifi-networks", "wifi-keyboard", "wifi-pin") or serve:
        # the Kindle's own port 80, so the address is as on the Kindle
        s = sh.session(env={"LECTIO_WIFI_IP": "192.168.1.23", "LECTIO_WIFI_PORT": "80"})
        s.press("sss" + "e")                   # Home -> Wi-Fi transfer
        sh.save(s, "wifi-networks")
        s.press("e")                           # Home, the strongest
        s.press(type_keys("sunflower42"))
        sh.save(s, "wifi-keyboard")
        start = s.mark()
        s.send("ssss" + "dddd" + "e")          # from the 2 down to OK
        i = s.wait_line(lambda l: l.startswith("[wifi http "), start=start)
        url = "http://127.0.0.1:%d" % int(s.lines[i][len("[wifi http "):-1])
        pin = E.TrasferimentoWiFi.pin(s, start)
        web = E.TrasferimentoWiFi.browser()
        start = s.mark()
        E.TrasferimentoWiFi.login(web, url, pin)
        s.wait_line(lambda l: l.startswith("[refresh "), start=start)   # "A browser typed the PIN"
        sh.save(s, "wifi-pin")
        if serve:                              # for the picture of the page, in a browser
            print("the page: %s  PIN %s  (Enter: stop)" % (url, pin), flush=True)
            sys.stdin.readline()
        sh.done(s)

    # the Codex theme, the default, has the pictures above; its sleep screen with the logo
    if sh.want("codex-sleep"):
        s = sh.session(prepare="sleep_screen 2\n")
        start = s.mark()
        s.wait_line(lambda l: l == "[refresh full]", start=start, timeout=E.SAVER_IDLE_S + 10)
        sh.save(s, "codex-sleep")
        sh.done(s)

    # the Classic theme: Home, the Library, Settings, the sleep screen with the logo
    if sh.want("classic-home", "classic-library", "classic-settings", "classic-sleep"):
        s = sh.session(prepare="theme 0\nsleep_screen 2\n")
        s.press("e")                           # Continue reading, a few pages, back Home
        s.press("n" * 5)
        s.press("b")
        sh.save(s, "classic-home")
        s.press("s" + "e")                     # Library
        sh.save(s, "classic-library")
        s.press("h")
        s.press("m")                           # Settings: the Text tab
        sh.save(s, "classic-settings")
        s.press("h")
        start = s.mark()                       # the sleep screen: the classic logo
        s.wait_line(lambda l: l == "[refresh full]", start=start, timeout=E.SAVER_IDLE_S + 10)
        sh.save(s, "classic-sleep")
        sh.done(s)

    # the Tactical theme: Home, Settings in tabs, the Library, the sleep screen with the logo
    if sh.want("tactical-home", "tactical-settings", "tactical-library", "tactical-sleep"):
        s = sh.session(prepare="theme 1\nsleep_screen 2\n")
        s.press("e")                           # Continue reading, a few pages, back Home
        s.press("n" * 5)
        s.press("b")
        sh.save(s, "tactical-home")
        s.press("s" + "e")                     # Library
        sh.save(s, "tactical-library")
        s.press("h")
        s.press("s" * 5 + "e")                 # Settings: Text, then Display
        s.press("dd")
        sh.save(s, "tactical-settings")
        s.press("h")
        start = s.mark()                       # the sleep screen: the tactical logo
        s.wait_line(lambda l: l == "[refresh full]", start=start, timeout=E.SAVER_IDLE_S + 10)
        sh.save(s, "tactical-sleep")
        sh.done(s)

    for name, parts in COMPOSITIONS:            # the themes side by side, from the pictures in OUT
        if sh.want(name, *parts) and all(os.path.exists(os.path.join(OUT, p + ".png")) for p in parts):
            compose(os.path.join(OUT, name + ".png"), [read_png(os.path.join(OUT, p + ".png")) for p in parts])
            sh.made.append(name)

    print("made:", " ".join(sh.made))


if __name__ == "__main__":
    main()
