"""End-to-end tests: whole sessions in the PC simulator (build/lectio-e2e, the
`make host` backend with short delays) and in the SDL simulator
(build/lectio-sim-e2e, headless). Every test gets its own drive made by
fixtures.py in a temporary folder; nothing touches sim/ or a real Kindle.

Keys are the letters of `make host`: w/a/s/d = 5-way, e = centre, n/p = page,
h = Home, m = Menu, b = Back, q = Power. The driver sends one key, then waits
for lectio's "[idle N]" (it has read N bytes and has nothing left to do), so
no test sleeps to guess when a screen is ready.

Screens are compared with tests/e2e/golden/*.pgm.gz. After a deliberate change
to how a screen looks: `make e2e-update`, look at the new images, commit them.
A failed comparison leaves the screen and a diff in build/e2e-failures/.

Run with `make e2e` (it builds what it needs)."""

import gzip
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import http.cookiejar
import urllib.parse
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.dont_write_bytecode = True                 # no __pycache__ in the repo
sys.path.insert(0, HERE)
import fixtures  # noqa: E402

HOST_BIN = os.path.join(ROOT, "build", "lectio-e2e")
SIM_BIN = os.path.join(ROOT, "build", "lectio-sim-e2e")
GOLDEN = os.path.join(HERE, "golden")
FAILURES = os.path.join(ROOT, "build", "e2e-failures")
UPDATE = os.environ.get("LECTIO_UPDATE_GOLDEN") == "1"
W, H = 600, 800
SAVER_IDLE_S = 4.0                             # SAVER_IDLE_MS of the e2e build (Makefile)


# ---- screens --------------------------------------------------------------------

def read_pgm(path):
    with open(path, "rb") as f:
        data = f.read()
    parts = data.split(b"\n", 3)                # P5, "W H", 255, pixels
    assert parts[0] == b"P5" and parts[1] == b"%d %d" % (W, H), path
    return parts[3]


def write_pgm(path, pixels):
    with open(path, "wb") as f:
        f.write(b"P5\n%d %d\n255\n" % (W, H) + pixels)


def differing(a, b, level=40):
    """Fraction of pixels whose gray differs by more than level."""
    return sum(1 for x, y in zip(a, b) if abs(x - y) > level) / float(W * H)


def masked(pixels, rects):
    """pixels with each (x, y, w, h) painted white: parts that change by themselves."""
    out = bytearray(pixels)
    for x, y, w, h in rects:
        for row in range(y, min(y + h, H)):
            out[row * W + x:row * W + min(x + w, W)] = b"\xff" * (min(x + w, W) - x)
    return bytes(out)


# the USB screen's line with the free space of the disk the tests run on
USB_FREE_SPACE = (0, 505, W, 32)
# "Preparing covers": the counter, the file name and the bar (which book is first depends on
# the order the computer's disk lists them)
PREPARING_FILE = (0, 440, W, 120)


def dark_fraction(pixels):
    return sum(1 for p in pixels if p < 128) / float(W * H)


# ---- one lectio session ------------------------------------------------------------

class Session:
    """lectio running on a fresh drive in its own folder."""

    def __init__(self, binary=HOST_BIN, prepare=None, lang=None, reuse=None, early_keys="", env=None):
        """reuse: the folder of an earlier session, to start again on its drive.
        early_keys: sent at once, before the first screen (keys pressed while starting).
        env: more environment variables (LECTIO_WIFI_PORT, LECTIO_WIFI_FAIL...)."""
        self.dir = reuse or tempfile.mkdtemp(prefix="lectio-e2e-")
        self.us = os.path.join(self.dir, "us") if reuse else fixtures.make_drive(self.dir)
        os.makedirs(os.path.join(self.us, ".lectio"), exist_ok=True)
        if lang:
            self.write(".lectio/lang", lang + "\n")
        if prepare:
            prepare(self)
        self.frames = tempfile.mkdtemp(prefix="frames-", dir=self.dir)
        env = dict(os.environ, LECTIO_E2E="1", LECTIO_FRAMES=self.frames, **(env or {}))
        self.lines, self.sent = [], 0
        self.cond = threading.Condition()
        self.proc = subprocess.Popen([binary], cwd=self.dir, env=env, stdin=subprocess.PIPE,
                                     stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        threading.Thread(target=self._read, daemon=True).start()
        if early_keys:
            self.proc.stdin.write(early_keys.encode())
            self.proc.stdin.flush()
            self.sent = len(early_keys)
        self.wait_idle()                       # the first screen (and the covers) are ready

    def _read(self):
        for raw in self.proc.stdout:
            with self.cond:
                self.lines.append(raw.decode("utf-8", "replace").rstrip("\n"))
                self.cond.notify_all()
        with self.cond:
            self.lines.append("[exit]")
            self.cond.notify_all()

    def wait_line(self, test, timeout=20, start=0):
        """Index of the first line from start that passes test."""
        end = time.monotonic() + timeout
        with self.cond:
            while True:
                for i in range(start, len(self.lines)):
                    if test(self.lines[i]):
                        return i
                left = end - time.monotonic()
                if left <= 0:
                    raise AssertionError("timeout; last output:\n  " + "\n  ".join(self.lines[-15:]))
                self.cond.wait(left)

    def wait_idle(self, timeout=20):
        want = "[idle %d]" % self.sent
        return self.wait_line(lambda l: l == want or l == "[exit]", timeout)

    def press(self, keys):
        for k in keys:
            self.proc.stdin.write(k.encode())
            self.proc.stdin.flush()
            self.sent += 1
            self.wait_idle()

    def refreshes(self):
        """(kind, (x, y, w, h)) of every refresh so far, in order."""
        out = []
        with self.cond:
            for l in self.lines:
                if l.startswith("[refresh "):
                    f = l[1:-1].split()
                    box = tuple(int(v) for v in f[2:6]) if len(f) == 6 else (0, 0, W, H)
                    out.append((f[1], box))
        return out

    def send(self, keys):
        """keys without waiting: for screens that poll the network and never say [idle]."""
        self.proc.stdin.write(keys.encode())
        self.proc.stdin.flush()
        self.sent += len(keys)

    def press_burst(self, keys):
        """keys all at once, as presses that queue up while the panel is busy."""
        self.proc.stdin.write(keys.encode())
        self.proc.stdin.flush()
        self.sent += len(keys)
        self.wait_idle()

    def mark(self):
        """Where the output is now: wait_line(..., start=mark) sees only what follows."""
        with self.cond:
            return len(self.lines)

    def close(self):
        """End of input: lectio exits, as `make host` does."""
        if self.proc.poll() is None:
            try:
                self.proc.stdin.close()
            except BrokenPipeError:
                pass
        try:
            return self.proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            return self.proc.wait()

    def cleanup(self, keep_drive=False):
        self.close()
        if not keep_drive:
            shutil.rmtree(self.dir, ignore_errors=True)

    # files on the drive
    def path(self, rel):
        return os.path.join(self.us, rel)

    def read(self, rel):
        try:
            with open(self.path(rel), encoding="utf-8") as f:
                return f.read()
        except FileNotFoundError:
            return None

    def write(self, rel, text):
        with open(self.path(rel), "w", encoding="utf-8") as f:
            f.write(text)

    def record(self, rel, book):
        """The fields of book's line in a records file (pos, bookmarks...), or None."""
        for line in (self.read(rel) or "").splitlines():
            name, _, rest = line.partition("\t")
            if name == book:
                return rest.split("\t")
        return None

    # what was shown
    def frame_list(self):
        return sorted(os.listdir(self.frames))

    def frame(self, i=-1):
        names = self.frame_list()
        return read_pgm(os.path.join(self.frames, names[i])), names[i]


EPUB = "books/Il giardino.epub"
PDF = "books/Appunti di viaggio.pdf"


class E2E(unittest.TestCase):
    def session(self, **kw):
        s = Session(**kw)
        self.addCleanup(s.cleanup)
        return s

    def assert_golden(self, pixels, name, tolerance=0.003, ignore=()):
        """The screen matches tests/e2e/golden/name.pgm.gz (or becomes it with UPDATE).
        ignore: rectangles left out of the comparison (and blank in the image)."""
        path = os.path.join(GOLDEN, name + ".pgm.gz")
        pixels = masked(pixels, ignore)
        if UPDATE or not os.path.exists(path):
            if not UPDATE:
                self.fail("no golden image %s: run `make e2e-update` and check it" % name)
            with gzip.GzipFile(path, "wb", mtime=0) as f:
                f.write(b"P5\n%d %d\n255\n" % (W, H) + pixels)
            return
        with gzip.open(path, "rb") as f:
            want = f.read().split(b"\n", 3)[3]
        diff = differing(pixels, want)
        if diff > tolerance:
            os.makedirs(FAILURES, exist_ok=True)
            write_pgm(os.path.join(FAILURES, name + "-got.pgm"), pixels)
            write_pgm(os.path.join(FAILURES, name + "-want.pgm"), want)
            write_pgm(os.path.join(FAILURES, name + "-diff.pgm"),
                      bytes(0 if abs(a - b) > 40 else 255 for a, b in zip(pixels, want)))
            self.fail("%s: %.2f%% of the screen differs (see %s)" % (name, diff * 100, FAILURES))


# ---- the tests ------------------------------------------------------------------------

class Avvio(E2E):
    def test_si_apre_sulla_home_con_la_libreria(self):
        """All'avvio compare la Home, senza libri iniziati"""
        s = self.session()
        self.assert_golden(s.frame()[0], "home_iniziale", ignore=[CODEX_DAY])

    def test_le_copertine_si_preparano_una_volta_per_libro(self):
        """Le copertine si preparano solo per i veri libri: niente ritagli né cartella system"""
        s = self.session()
        covers = sorted(os.listdir(s.path(".lectio/covers")))
        self.assertEqual(len(covers), 3, covers)
        self.assertGreater(len(s.frame_list()), 1)          # "Preparing covers", then Home
        home, _ = s.frame()
        s.cleanup(keep_drive=True)
        again = Session(reuse=s.dir)           # the same drive: nothing to prepare
        self.addCleanup(again.cleanup)
        self.assertEqual(sorted(os.listdir(again.path(".lectio/covers"))), covers)
        self.assertEqual(len(again.frame_list()), 1)
        self.assertLess(differing(home, again.frame(0)[0]), 0.001)

    def test_avvio_dall_indice(self):
        """Alla seconda accensione la Home viene dall'indice e, se i libri sono gli stessi, non si ridisegna"""
        s = self.session()
        self.assertIsNotNone(s.read(".lectio/library"))
        s.cleanup(keep_drive=True)
        again = Session(reuse=s.dir)
        self.addCleanup(again.cleanup)
        self.assertEqual(len(again.frame_list()), 1, again.frame_list())

    def test_copertine_cancellate_si_rifanno(self):
        """Se la cache delle copertine si svuota, i titoli restano e le copertine si rifanno quando servono"""
        s = self.session()
        s.cleanup(keep_drive=True)
        covers = os.path.join(s.us, ".lectio", "covers")
        for f in os.listdir(covers):
            os.remove(os.path.join(covers, f))
        again = Session(reuse=s.dir, prepare=lambda x: x.write(".lectio/settings", "view 1\n"))
        self.addCleanup(again.cleanup)
        self.assertEqual(len(again.frame_list()), 1)   # titles from the index: nothing to prepare
        again.press("e")                       # the cover grid
        self.assertEqual(len(os.listdir(covers)), 3)
        again.press("d")
        self.assert_golden(again.frame()[0], "libreria_copertine")

    def test_libro_nuovo_dopo_l_avvio(self):
        """Un libro comparso mentre Lectio era spento si vede subito dopo la Home"""
        s = self.session()
        s.cleanup(keep_drive=True)
        fixtures.text(os.path.join(s.us, "books", "Nuovo.txt"), 5)
        again = Session(reuse=s.dir)
        self.addCleanup(again.cleanup)
        self.assertGreater(len(again.frame_list()), 1)    # Home, the new cover, Home again
        self.assertIn("books/Nuovo.txt", again.read(".lectio/library"))
        again.press("e")                       # Library
        self.assert_golden(again.frame()[0], "libreria_con_libro_nuovo")

    def test_indietro_rimanda_le_copertine(self):
        """Indietro durante «Preparo le copertine» si ferma dopo il primo libro; le altre restano per dopo"""
        s = self.session(early_keys="b")
        covers = os.path.join(s.us, ".lectio", "covers")
        self.assertEqual(len(os.listdir(covers)), 1)
        index = s.read(".lectio/library").splitlines()
        self.assertEqual(sum(1 for l in index if l.split("\t")[2] == ""), 2, index)
        s.press("e")                           # the Library opens with all three books
        self.assertEqual(len(os.listdir(covers)), 1)    # the list makes no covers
        s.cleanup(keep_drive=True)
        again = Session(reuse=s.dir)           # next start: the rest is made
        self.addCleanup(again.cleanup)
        self.assertEqual(len(os.listdir(covers)), 3)
        again.press("e")
        self.assert_golden(again.frame()[0], "libreria_recenti")

    def test_la_preparazione_mostra_piu_tardi(self):
        """La schermata «Preparo le copertine» dice che Indietro rimanda a più tardi"""
        s = self.session(lang="it")
        first = read_pgm(os.path.join(s.frames, s.frame_list()[0]))
        self.assert_golden(masked(first, [PREPARING_FILE]), "preparo_copertine")

    def test_spostare_la_selezione_non_fa_un_refresh_completo(self):
        """Spostare la selezione nella Home aggiorna solo il menu, con l'onda veloce"""
        s = self.session()
        before = len(s.frame_list())
        s.press("s")
        new = s.frame_list()[before:]
        self.assertEqual(len(new), 1, new)
        self.assertTrue(new[0].endswith("-area.pgm"), new)
        x, y, w, h = s.refreshes()[-1][1]
        self.assertLess(w * h, W * H // 10)    # a small part of the screen

    def test_nella_griglia_le_copertine_in_grigio(self):
        """Nella griglia delle copertine si aggiornano solo le due copertine, a grigi"""
        s = self.session(prepare=lambda s: s.write(".lectio/settings", "view 1\n"))
        s.press("e")                           # Library, as covers
        before = len(s.frame_list())
        s.press("d")
        new = s.frame_list()[before:]
        self.assertEqual(len(new), 1, new)
        self.assertTrue(new[0].endswith("-areagray.pgm"), new)
        self.assert_golden(s.frame()[0], "libreria_copertine")

    def test_il_pannello_mostra_sempre_lo_schermo(self):
        """Rifacendo il pannello refresh dopo refresh, coincide sempre con lo schermo"""
        s = self.session()
        s.press("ss" + "ww")                   # Home up and down
        s.press("e" + "ss" + "w")              # Library, rows
        s.press("m" + "s" + "b")               # options of a book, closed
        s.press("ww" + "d" + "s")              # the tabs, Title, back to the list
        s.press("h" + "m" + "sss")             # Settings: the Text tab, rows
        s.press("e" + "b")                     # a setting's menu, closed
        s.press("dd" + "ss" + "e" + "se")      # the Display tab, Library view: Covers
        s.press("h" + "e" + "dds" + "a")       # the cover grid
        panel = bytearray(b"\xff" * (W * H))
        names = s.frame_list()
        refreshes = s.refreshes()
        self.assertEqual(len(names), len(refreshes))
        for name, (kind, box) in zip(names, refreshes):
            frame = read_pgm(os.path.join(s.frames, name))
            x, y, w, h = box
            for row in range(y, y + h):
                panel[row * W + x:row * W + x + w] = frame[row * W + x:row * W + x + w]
            self.assertEqual(differing(bytes(panel), frame, level=0), 0.0,
                             "dopo %s il pannello non coincide con lo schermo" % name)


class Libreria(E2E):
    def test_elenco_dei_libri(self):
        """La Libreria elenca i tre libri, il più recente in cima"""
        s = self.session()
        s.press("e")
        self.assert_golden(s.frame()[0], "libreria_recenti")

    def test_cartelle(self):
        """Le Cartelle mostrano books con i suoi tre libri e la sottocartella"""
        s = self.session()
        s.press("se")                          # Folders
        s.press("e")                           # into books/
        self.assert_golden(s.frame()[0], "cartella_books")

    def test_progressi_dopo_la_lettura(self):
        """Tornando dal libro la Libreria mostra subito la percentuale letta"""
        s = self.session()
        s.press("ee")
        s.press("n" * 12)
        s.press("b")
        self.assertEqual(s.record(".lectio/pos", EPUB)[1], "12")
        self.assert_golden(s.frame()[0], "libreria_dopo_lettura")

    def test_cancellare_un_libro(self):
        """Cancellare un libro lo toglie dal disco, dalla Libreria e dalla cache delle copertine"""
        s = self.session()
        s.press("e")                           # Library: the EPUB first
        s.press("m" + "sss" + "e")             # options: Delete
        s.press("s" + "e")                     # confirm
        self.assertFalse(os.path.exists(s.path(EPUB)))
        self.assertEqual(len(os.listdir(s.path(".lectio/covers"))), 2)
        self.assert_golden(s.frame()[0], "libreria_senza_epub")

    def test_informazioni_di_un_libro(self):
        """Le opzioni di un libro mostrano titolo e autore presi dall'EPUB"""
        s = self.session()
        s.press("e")                           # Library
        s.press("m")                           # options of the selected book
        s.press("se")                          # Information
        self.assert_golden(s.frame()[0], "informazioni_libro")


class Lettura(E2E):
    def open_epub(self, s):
        s.press("ee")                          # Library, the newest book (the EPUB)
        self.assertIsNotNone(s.record(".lectio/pos", EPUB), "posizione non scritta all'apertura")

    def test_la_prima_pagina_di_un_epub(self):
        """Un EPUB si apre sulla prima pagina, con la barra di stato"""
        s = self.session()
        self.open_epub(s)
        self.assert_golden(s.frame()[0], "lettore_epub")

    def test_la_posizione_si_scrive_ogni_dieci_pagine(self):
        """La posizione si scrive all'apertura, poi ogni 10 pagine, non a ogni pagina"""
        s = self.session()
        self.open_epub(s)
        s.press("n" * 9)
        self.assertEqual(s.record(".lectio/pos", EPUB)[1], "0")
        s.press("n")
        self.assertEqual(s.record(".lectio/pos", EPUB)[1], "10")

    def test_chiudere_il_libro_scrive_la_posizione(self):
        """Tornare alla Libreria scrive la pagina a cui si è arrivati"""
        s = self.session()
        self.open_epub(s)
        s.press("nnn")
        s.press("b")
        self.assertEqual(s.record(".lectio/pos", EPUB)[:2], ["0", "3"])

    def test_riaprire_torna_alla_stessa_pagina(self):
        """Riaprendo il libro si ritrova la stessa pagina"""
        s = self.session()
        self.open_epub(s)
        s.press("nnnn")
        page, _ = s.frame()
        s.press("b")
        s.press("e")                           # the book is first in Recent
        self.assertLess(differing(page, s.frame()[0]), 0.001)

    def test_pagina_indietro(self):
        """Avanti e poi indietro riporta la stessa pagina"""
        s = self.session()
        self.open_epub(s)
        first, _ = s.frame()
        s.press("np")
        self.assertLess(differing(first, s.frame()[0]), 0.001)

    def test_capitolo_dall_indice(self):
        """Scegliere il secondo capitolo dall'indice porta al suo inizio"""
        s = self.session()
        self.open_epub(s)
        s.press("me")                          # book menu, Contents
        s.press("se")                          # Capitolo 2
        s.press("b")
        rec = s.record(".lectio/pos", EPUB)
        self.assertEqual(rec[:2], ["1", "0"])

    def test_segnalibro(self):
        """Un segnalibro aggiunto dal menu finisce nel file dei segnalibri"""
        s = self.session()
        self.open_epub(s)
        s.press("nn")
        s.press("m" + "ss" + "e")              # Contents, Go to %, Add bookmark
        rec = s.record(".lectio/bookmarks", EPUB)
        self.assertIsNotNone(rec)
        self.assertTrue(rec[0].startswith("0|"), rec)
        self.assert_golden(s.frame()[0], "lettore_segnalibro")

    def test_segnalibro_nei_ritagli_in_italiano(self):
        """In italiano un segnalibro va anche in I miei ritagli.txt, dopo i ritagli che c'erano"""
        old = "\ufeffVecchio libro (Autore)\r\n- Segnalibro Pos. 12  | Aggiunto il domenica 3 luglio 16 11:16:42\r\n\r\n\r\n==========\r\n"
        s = self.session(lang="it", prepare=lambda s: (os.makedirs(s.path("documents"), exist_ok=True),
                                                        s.write("documents/I miei ritagli.txt", old)))
        self.open_epub(s)
        s.press("nn")
        s.press("m" + "ss" + "e")              # Add bookmark
        clip = open(s.path("documents/I miei ritagli.txt"), "rb").read().decode("utf-8")
        self.assertTrue(clip.startswith(old), clip)
        new = clip[len(old):]
        self.assertRegex(new, r"^[^\r\n]+\r\n- Il tuo segnalibro al \d+% \| Aggiunto il [^\r\n]+\r\n\r\n\r\n==========\r\n$")

    def test_modalita_notte(self):
        """La modalità notte mostra la pagina bianca su nero e resta nelle impostazioni"""
        s = self.session()
        self.open_epub(s)
        s.press("m" + "s" * 5 + "e")           # ... Time left, Text, Night mode
        self.assertIn("night 1", s.read(".lectio/settings"))
        self.assertGreater(dark_fraction(s.frame()[0]), 0.8)

    def test_la_pagina_e_gia_pronta(self):
        """Girando pagina avanti o indietro, la pagina nuova era già pronta: si mostra subito"""
        s = self.session()
        self.open_epub(s)
        s.press("nnn")
        for key in "nnppppn":
            start = s.mark()
            s.press(key)
            out = s.lines[start:]
            first = next((i for i, l in enumerate(out) if l.startswith("[refresh")), len(out))
            early = [l for l in out[:first] if l.startswith("[render")]
            self.assertFalse(early, "tasto %s: pagina preparata solo dopo il tasto %s" % (key, early))

    def test_pagine_in_coda_un_solo_refresh(self):
        """Cinque «avanti» arrivati insieme portano 5 pagine più avanti con un solo refresh"""
        s = self.session()
        self.open_epub(s)
        s.press("nn")
        before = len(s.frame_list())
        s.press_burst("nnnnn")
        self.assertEqual(len(s.frame_list()) - before, 1, s.frame_list()[before:])
        s.press("b")
        self.assertEqual(s.record(".lectio/pos", EPUB)[:2], ["0", "7"])

    def test_pagine_in_coda_poi_menu(self):
        """Un tasto diverso in coda dopo i giri di pagina non si perde: il menu si apre"""
        s = self.session()
        self.open_epub(s)
        s.press_burst("nnm")
        s.press("b")                           # closes the book menu, stays in the book
        s.press("b")                           # back to the Library
        self.assertEqual(s.record(".lectio/pos", EPUB)[:2], ["0", "2"])

    def test_margini_senza_riaprire(self):
        """Cambiare i margini da Standard a Larghi tiene il capitolo e cambia l'impaginazione"""
        s = self.session()
        self.open_epub(s)
        layout = s.record(".lectio/pos", EPUB)[4]
        s.press("me")                          # Contents
        s.press("se")                          # Capitolo 2
        s.press("m" + "ssss" + "e")            # book menu: Text
        s.press("ssss" + "e")                  # Margins
        s.press("s" + "e")                     # Broad
        s.press("b")
        after = s.record(".lectio/pos", EPUB)
        self.assertEqual(after[0], "1")        # still in Capitolo 2
        self.assertNotEqual(after[4], layout)  # another layout
        self.assertIn("margin 2", s.read(".lectio/settings"))

    def test_un_pdf(self):
        """Un PDF si apre adattato alla larghezza dello schermo"""
        s = self.session()
        s.press("e" + "s" + "e")               # Library, second (the PDF), open
        self.assertIsNotNone(s.record(".lectio/pos", PDF))
        self.assert_golden(s.frame()[0], "lettore_pdf")


NOTES_BOOK = "books/Con le note.epub"


def with_notes(s):
    fixtures.epub_notes(s.path(NOTES_BOOK))


# the book menu of the notes book (no contents): Go to %, Add bookmark, Time left, Text,
# Night mode, Status bar, Notes and links, Highlight, [Highlights], Screenshot, Back
MENU_LINKS, MENU_HIGHLIGHT, MENU_HIGHLIGHTS = 6, 7, 8


class Note(E2E):
    def test_scegliere_un_link(self):
        """«Note e link» evidenzia il primo link della pagina, il richiamo [1]"""
        s = self.session(prepare=with_notes)
        s.press("ee")
        s.press("m" + "s" * MENU_LINKS + "e")
        self.assert_golden(s.frame()[0], "link_scelto")

    def test_seguire_una_nota(self):
        """OK segue il link fino alla nota, in fondo al libro"""
        s = self.session(prepare=with_notes)
        s.press("ee")
        s.press("m" + "s" * MENU_LINKS + "e")
        s.press("e")                           # follow [1]
        s.press("h")                           # leave from the note
        self.assertEqual(s.record(".lectio/pos", NOTES_BOOK)[0], "2")   # the notes chapter

    def test_indietro_torna_al_testo(self):
        """Dopo una nota, Indietro torna alla pagina di partenza; un altro Indietro chiude il libro"""
        s = self.session(prepare=with_notes)
        s.press("ee")
        page, _ = s.frame()
        s.press("m" + "s" * MENU_LINKS + "e")
        s.press("s")                           # the second link, [2]
        s.press("e")
        self.assertGreater(differing(page, s.frame()[0]), 0.05)
        s.press("b")                           # back to the text
        self.assertLess(differing(page, s.frame()[0]), 0.001)
        s.press("b")                           # out of the book
        self.assertEqual(s.record(".lectio/pos", NOTES_BOOK)[:2], ["0", "0"])
        self.assert_golden(s.frame()[0], "libreria_con_note")

    def test_evidenziare(self):
        """Un passaggio scelto parola per parola resta sulla pagina e finisce in My Clippings.txt"""
        s = self.session(prepare=with_notes)
        s.press("ee")
        s.press("m" + "s" * MENU_HIGHLIGHT + "e")
        s.press("dd" + "ss")                   # the third line's first word
        s.press("e")                           # start
        s.press("s")                           # to the next line
        s.press("e")                           # highlight
        rec = s.record(".lectio/highlights", NOTES_BOOK)
        self.assertEqual(len(rec), 1, rec)
        self.assertTrue(rec[0].endswith("|parola racconto strada lettura inchiostro parola"), rec)
        clip = open(s.path("documents/My Clippings.txt"), "rb").read().decode("utf-8")
        self.assertTrue(clip.startswith("\ufeffCon le note (Lia Neri)\r\n- Your Highlight at 0% | Added on "), clip)
        self.assertTrue(clip.endswith("\r\n\r\nparola racconto strada lettura inchiostro parola\r\n==========\r\n"))
        self.assert_golden(s.frame()[0], "pagina_evidenziata")

    def test_evidenziare_in_italiano(self):
        """In italiano il passaggio finisce in I miei ritagli.txt, scritto come dal Kindle italiano"""
        s = self.session(prepare=with_notes, lang="it")
        s.press("ee")
        s.press("m" + "s" * MENU_HIGHLIGHT + "e")
        s.press("e" + "e")                     # one word: "Capitolo"
        clip = open(s.path("documents/I miei ritagli.txt"), "rb").read().decode("utf-8")
        self.assertTrue(clip.startswith("\ufeffCon le note (Lia Neri)\r\n- La tua evidenziazione al 0% | Aggiunto il "), clip)
        self.assertRegex(clip, r"Aggiunto il (lunedì|martedì|mercoledì|giovedì|venerdì|sabato|domenica) \d+ [a-z]+ \d\d ")
        self.assertFalse(os.path.exists(s.path("documents/My Clippings.txt")))

    def test_evidenziazione_dopo_un_cambio_di_carattere(self):
        """Cambiando la dimensione del carattere il passaggio resta evidenziato"""
        s = self.session(prepare=with_notes)
        s.press("ee")
        s.press("m" + "s" * MENU_HIGHLIGHT + "e")
        s.press("e" + "d" + "e")               # "Capitolo 1"
        s.press("m" + "sss" + "e")             # Text
        s.press("e" + "s" + "e")               # Font size: one larger
        gray = sum(1 for p in s.frame()[0] if 120 <= p <= 200)
        self.assertGreater(gray, 2000)          # the light gray behind the title

    def test_togliere_un_evidenziazione(self):
        """Dall'elenco delle evidenziazioni se ne toglie una; il ritaglio resta, come sul Kindle"""
        s = self.session(prepare=with_notes)
        s.press("ee")
        s.press("m" + "s" * MENU_HIGHLIGHT + "e")
        s.press("e" + "e")                     # one word: "Capitolo"
        self.assertIsNotNone(s.record(".lectio/highlights", NOTES_BOOK))
        s.press("m" + "s" * MENU_HIGHLIGHTS + "e")   # Highlights
        s.press("e")                           # the only one
        s.press("s" + "e")                     # Remove highlight
        self.assertIsNone(s.record(".lectio/highlights", NOTES_BOOK))
        self.assertIn("Capitolo", open(s.path("documents/My Clippings.txt"), encoding="utf-8").read())


def with_files(s):
    open(s.path("books/foto.jpg"), "wb").write(b"\xff\xd8" + b"x" * 12000)
    os.makedirs(s.path("Altro"))
    fixtures.text(s.path("Altro/Diario.txt"), 3)   # a book in a folder to delete
    open(s.path("Altro/nota.docx"), "wb").write(b"x" * 500)
    os.makedirs(s.path("lectio-flash/backup"))
    open(s.path("lectio-flash/backup/p1.img"), "wb").write(b"x" * 10)


class File(E2E):
    def test_cartelle_mostrano_tutti_i_file(self):
        """Le Cartelle mostrano anche cartelle senza libri e file che non sono libri, con formato e dimensione"""
        s = self.session(prepare=with_files)
        s.press("se")                          # Folders
        self.assert_golden(s.frame()[0], "cartelle_con_file")

    def test_cancellare_un_file(self):
        """Un file che non è un libro si cancella dalle sue opzioni, dopo la conferma"""
        s = self.session(prepare=with_files)
        s.press("se" + "s" + "e")              # Folders, books/
        s.press("ss" + "m")                    # Racconti, Appunti, foto.jpg: options
        s.press("s" + "e")                     # Delete
        s.press("s" + "e")                     # confirm
        self.assertFalse(os.path.exists(s.path("books/foto.jpg")))
        self.assertTrue(os.path.exists(s.path(EPUB)))

    def test_cancellare_una_cartella(self):
        """Una cartella si cancella con tutto ciò che contiene; i suoi libri escono dalla libreria"""
        s = self.session(prepare=with_files)
        self.assertEqual(len(os.listdir(s.path(".lectio/covers"))), 4)
        s.press("se" + "m")                    # Folders, Altro (first): options
        s.press("e")                           # Delete folder
        s.press("s" + "e")                     # confirm
        self.assertFalse(os.path.exists(s.path("Altro")))
        self.assertEqual(len(os.listdir(s.path(".lectio/covers"))), 3)
        self.assertNotIn("Altro/Diario.txt", s.read(".lectio/library"))

    def test_lectio_flash_non_si_cancella(self):
        """lectio-flash, con il backup del Kindle, è segnata protetta e Menu lo spiega invece di cancellarla"""
        s = self.session(prepare=with_files)
        s.press("se" + "ss")                   # Folders: Altro, books, lectio-flash
        listed, _ = s.frame()
        s.press("m")                           # its options: only a notice
        notice, _ = s.frame()
        self.assertGreater(differing(listed, notice), 0.005)  # something was shown over the list
        s.press("e")                           # closes the notice
        self.assertTrue(os.path.exists(s.path("lectio-flash/backup/p1.img")))
        self.assert_golden(notice, "cartella_protetta")


class Sistema(E2E):
    def test_usb_scrive_la_posizione_e_mostra_la_sua_schermata(self):
        """Collegando l'USB durante la lettura, la posizione è scritta prima di cedere il disco"""
        s = self.session()
        s.press("ee")
        s.press("nnn")
        start = s.mark()
        open(os.path.join(s.dir, "usb_plugged"), "w").close()
        s.wait_line(lambda l: l == "[usb export]", start=start)
        self.assertEqual(s.record(".lectio/pos", EPUB)[:2], ["0", "3"])
        self.assert_golden(s.frame()[0], "usb", ignore=[USB_FREE_SPACE])
        start = s.mark()
        os.remove(os.path.join(s.dir, "usb_plugged"))
        s.wait_line(lambda l: l == "[usb unexport]", start=start)
        s.wait_idle()

    def test_lo_screensaver_scrive_la_posizione(self):
        """Prima dello screensaver la posizione è scritta; un tasto lo chiude e torna la pagina"""
        s = self.session()
        s.press("ee")
        s.press("nn")
        page, _ = s.frame()
        start = s.mark()
        s.wait_line(lambda l: l == "[refresh full]", start=start, timeout=SAVER_IDLE_S + 10)
        self.assertEqual(s.record(".lectio/pos", EPUB)[:2], ["0", "2"])
        self.assertGreater(differing(page, s.frame()[0]), 0.05)   # something else is shown
        s.press("w")                           # wakes it, and is swallowed
        self.assertLess(differing(page, s.frame()[0]), 0.001)
        self.assertEqual(s.record(".lectio/pos", EPUB)[:2], ["0", "2"])
        saved = [f for f in os.listdir(s.path(".lectio/covers")) if f.endswith("-600x800-full.pgm")]
        self.assertEqual(len(saved), 1, "la copertina a schermo intero non è stata salvata")

    def test_sospensione_profonda_scelta_dalle_impostazioni(self):
        """Sospensione profonda dalle Impostazioni: lo screensaver scrive mem, e il log racconta il risveglio"""
        s = self.session(prepare=lambda s: s.write(".suspend", ""))   # the PC's /sys/power/state
        s.press("m")                           # Settings
        s.press("ddd" + "e")                   # the System tab, Deep sleep: on
        self.assertIn("deep_sleep 1", s.read(".lectio/settings"))
        start = s.mark()
        s.wait_line(lambda l: l == "[refresh full]", start=start, timeout=SAVER_IDLE_S + 10)
        s.press("w")                           # wakes it, and is swallowed
        self.assertEqual(s.read(".suspend"), "mem")
        log = s.read(".lectio/log.txt")
        self.assertIn("suspend: mem, cpu", log)
        self.assertIn("suspend: resumed after", log)
        self.assertIsNone(s.read(".lectio/suspend-pending"), "il segno di sospensione è rimasto")

    def test_sospensione_mai_tornata_nel_log(self):
        """Un segno di sospensione rimasto dall'avvio precedente finisce nel log e poi sparisce"""
        s = self.session(prepare=lambda s: s.write(".lectio/suspend-pending", "mem 1000\n"))
        self.assertIn("suspend: the mem suspend at 1000 never resumed", s.read(".lectio/log.txt"))
        self.assertIsNone(s.read(".lectio/suspend-pending"))

    def test_memoria_nel_log(self):
        """Il log riporta la memoria all'avvio, aprendo e chiudendo un libro"""
        def fake_proc(s):
            os.makedirs(s.path(".proc"))
            s.write(".proc/meminfo", "MemTotal: 255152 kB\nMemFree: 120400 kB\n"
                                     "Buffers: 8200 kB\nCached: 40960 kB\n")
            s.write(".proc/status", "Name:\tlectio\nVmHWM:\t61440 kB\nVmRSS:\t40960 kB\n")
        s = self.session(prepare=fake_proc)
        s.press("ee")
        s.press("b")
        mem = [l.split(" ", 1)[1] for l in s.read(".lectio/log.txt").splitlines() if " mem " in l]
        self.assertEqual([l.split(":")[0] for l in mem], ["mem start", "mem book open", "mem book closed"])
        self.assertIn("available 165 MB of 249", mem[0])

    def test_tempi_nel_log_con_profile(self):
        """Con .lectio/profile il log riporta i tempi dei passaggi lenti; senza, nessuno"""
        def times(s):
            return {l.split(" ", 2)[2].split(":")[0] for l in (s.read(".lectio/log.txt") or "").splitlines()
                    if l.split(" ", 2)[1:2] == ["time"]}
        s = self.session()
        s.press("ee" + "n" * 10)
        self.assertEqual(times(s), set(), "tempi nel log senza .lectio/profile")
        s = self.session(prepare=lambda s: s.write(".lectio/profile", ""))
        s.press("ee" + "n" * 10)
        got = times(s)
        for name in ("lib_scan", "lib_sorted", "prepare", "prepare next", "save_position"):
            self.assertIn(name, got)

    def test_spegnimento(self):
        """Il tasto di accensione spegne Lectio lasciando la sua schermata"""
        s = self.session()
        s.press("q")
        self.assertEqual(s.close(), 0)
        self.assert_golden(s.frame()[0], "spento")

    def test_spegnimento_copertina_in_ogni_tema(self):
        """Spento con un libro aperto: la copertina sta sopra il titolo, in ogni tema"""
        for theme, name in ((0, "spento_classico"), (1, "spento_tattico"), (2, "spento_codex")):
            s = self.session(prepare=lambda s, t=theme: s.write(".lectio/settings", "theme %d\n" % t))
            s.press("ee")                      # a book open: its cover on the power-off screen
            s.press("q")
            self.assertEqual(s.close(), 0)
            self.assert_golden(s.frame()[0], name, ignore=[TACTICAL_TIME] if theme == 1 else ())

    def test_lingua_italiana(self):
        """Scegliendo l'italiano nelle Impostazioni, le schermate si traducono"""
        s = self.session()
        s.press("m")                           # Settings
        s.press("dd" + "e" + "s" + "e")        # the Display tab, Language, Italiano
        self.assertEqual((s.read(".lectio/lang") or "").strip(), "it")
        self.assert_golden(s.frame()[0], "impostazioni_italiano")

    def test_home_in_italiano(self):
        """Con la lingua già scelta, la Home parte in italiano"""
        s = self.session(lang="it")
        self.assert_golden(s.frame()[0], "home_italiano", ignore=[CODEX_DAY])

    def test_tema_codex(self):
        """Senza impostazioni il tema è Codex; dalle Impostazioni si passa al classico"""
        s = self.session()
        s.press("m")                           # Settings: the Text tab
        s.press("dd")                          # Display
        self.assert_golden(s.frame()[0], "impostazioni_codex")
        s.press("s" + "e")                     # Theme: the menu opens on Codex
        self.assert_golden(s.frame()[0], "menu_tema_codex")
        s.press("ww" + "e")                    # Classic
        self.assertIn("theme 0", s.read(".lectio/settings"))
        self.assert_golden(s.frame()[0], "impostazioni_classico")   # value pills, still on Theme

    def test_tema_tattico(self):
        """Il tema tattico: Home con la scheda del libro, Impostazioni a schede, ritorno al classico"""
        s = self.session(prepare=lambda s: s.write(".lectio/settings", "theme 1\n"))
        self.assert_golden(s.frame()[0], "home_tattico", ignore=[TACTICAL_DAY, TACTICAL_TIME])
        s.press("m")                           # Settings: the Text tab
        s.press("dd")                          # Display
        self.assert_golden(s.frame()[0], "impostazioni_tattico", ignore=[TACTICAL_TIME])
        s.press("s" + "e" + "w" + "e")         # Theme: Classic
        self.assertIn("theme 0", s.read(".lectio/settings"))
        s.press("h")                           # Home, classic again
        self.assert_golden(s.frame()[0], "home_dopo_tattico")

    def test_ora_dalla_rete_all_avvio(self):
        """Con una rete salvata Lectio chiede l'ora alla rete all'avvio, la salva e prende il fuso di Roma"""
        s = self.session(lang="it", env={"LECTIO_WIFI_TIME": "ok"},
                         prepare=lambda s: s.write(".lectio/wifi.txt", WIFI_TXT))
        s.press("s")                           # a key: the answer is read while waiting for keys
        log = s.read(".lectio/log.txt")
        self.assertIn("clock: asking the network for the time (Casa)", log)
        self.assertIn("clock: set from the network", log)
        self.assertTrue((s.read(".lectio/net-time") or "").strip().isdigit())
        self.assertEqual((s.read(".lectio/timezone") or "").strip(), "CET-1CEST,M3.5.0,M10.5.0/3")

    def test_ora_dalla_rete_non_ogni_volta(self):
        """L'ora presa dalla rete da poco non si chiede di nuovo; senza rete salvata o spenta mai"""
        now = str(int(time.time()) - 3600)
        s = self.session(prepare=lambda s: (s.write(".lectio/wifi.txt", WIFI_TXT),
                                            s.write(".lectio/net-time", now + "\n")))
        s.press("s")
        self.assertNotIn("asking the network", s.read(".lectio/log.txt"))
        s = self.session()                     # no wifi.txt
        s.press("s")
        self.assertNotIn("asking the network", s.read(".lectio/log.txt"))
        s = self.session(prepare=lambda s: (s.write(".lectio/wifi.txt", WIFI_TXT),
                                            s.write(".lectio/settings", "net_time 0\n")))
        s.press("s")
        self.assertNotIn("asking the network", s.read(".lectio/log.txt"))

    def test_ora_dalla_rete_che_non_risponde(self):
        """Se la rete non dà l'ora Lectio lo scrive nel log e non cambia nulla"""
        s = self.session(prepare=lambda s: s.write(".lectio/wifi.txt", WIFI_TXT))
        s.press("s")
        self.assertIn("clock: no time from the network", s.read(".lectio/log.txt"))
        self.assertIsNone(s.read(".lectio/net-time"))

    def test_impostazioni_rovinate(self):
        """Un file di impostazioni rovinato non ferma Lectio"""
        s = self.session(prepare=lambda s: s.write(".lectio/settings", "font zzz\n\0\0garbage\nnight\n"))
        s.press("ee")
        self.assertIsNotNone(s.record(".lectio/pos", EPUB))


# the Codex Home: today's date over the title page
CODEX_DAY = (0, 62, W, 26)
# the tactical Home: the plate with today's date; every tactical header: the time
TACTICAL_DAY = (0, 62, 320, 70)
TACTICAL_TIME = (400, 0, 160, 48)

# the Wi-Fi transfer screen: the address (its port changes) and the free space of the test disk
WIFI_URL = (0, 125, W, 55)
WIFI_PIN = (0, 255, W, 70)                     # random each time
WIFI_FREE_SPACE = (0, 505, W, 32)
WIFI_TXT = "ssid=Casa\npassword=segreta123\n"
# what iwlist answers on the Kindle (wireless_tools 29), for the pretend search
IWLIST = """wlan0     Scan completed :
          Cell 01 - Address: 4C:BA:7D:38:87:E5
                    ESSID:"Casa"
                    Frequency:2.422 GHz (Channel 3)
                    Quality=40/94  Signal level=-60 dBm  Noise level=-95 dBm
                    Encryption key:on
                    IE: IEEE 802.11i/WPA2 Version 1
                        Authentication Suites (1) : PSK
          Cell 02 - Address: 11:22:33:44:55:66
                    ESSID:"Caff\\xC3\\xA8 Rossi"
                    Frequency:2.437 GHz (Channel 6)
                    Quality=20/94  Signal level=-78 dBm
                    Encryption key:off
          Cell 03 - Address: 11:22:33:44:55:77
                    ESSID:"Ufficio"
                    Frequency:2.462 GHz (Channel 11)
                    Signal level=-70 dBm
                    Encryption key:on
                    IE: IEEE 802.11i/WPA2 Version 1
                        Authentication Suites (1) : 802.1x
"""
# the keyboard's first page (src/osk.c), to type with the 5-way
OSK_ROWS = ["1234567890", "qwertyuiop", "asdfghjkl@", "zxcvbnm.-_"]


def osk_keys(text, row=1, col=0):
    """The 5-way presses that type text (lowercase and digits) from the q, then OK."""
    keys = ""
    for ch in text:
        r = next(i for i, l in enumerate(OSK_ROWS) if ch in l)
        c = OSK_ROWS[r].index(ch)
        keys += ("s" * (r - row) if r > row else "w" * (row - r)) + ("d" * (c - col) if c > col else "a" * (col - c)) + "e"
        row, col = r, c
    return keys + "s" * (4 - row) + "d" * (4 - col // 2) + "e"   # the actions row: OK


def scan_file(s):
    with open(os.path.join(s.dir, "scan.txt"), "w") as f:
        f.write(IWLIST)


class TrasferimentoWiFi(E2E):
    def open_transfer(self, login=True, **kw):
        """Home -> Wi-Fi transfer with the PC's pretend Wi-Fi; the session and the page's address."""
        s = self.session(env={"LECTIO_WIFI_PORT": "0"},
                         prepare=lambda s: s.write(".lectio/wifi.txt", WIFI_TXT), **kw)
        s.press("ss")                          # Library, Folders, Wi-Fi transfer
        start = s.mark()
        s.send("e")
        i = s.wait_line(lambda l: l.startswith("[wifi http "), start=start)
        url = "http://127.0.0.1:%d" % int(s.lines[i][len("[wifi http "):-1])
        self.web = self.browser()
        if login:                              # the PIN the Kindle shows
            answer = self.login(self.web, url, self.pin(s, start))
            self.assertEqual(answer.url, url + "/")
        return s, url

    @staticmethod
    def browser():
        """A browser of its own: cookies kept, redirects followed."""
        return urllib.request.build_opener(urllib.request.HTTPCookieProcessor(http.cookiejar.CookieJar()))

    @staticmethod
    def pin(s, start=0):
        """The last PIN the Kindle showed after start."""
        i = s.wait_line(lambda l: l.startswith("[wifi pin "), start=start)
        while True:
            try:
                i = s.wait_line(lambda l: l.startswith("[wifi pin "), start=i + 1, timeout=0.2)
            except AssertionError:
                return s.lines[i][len("[wifi pin "):-1]

    @staticmethod
    def login(web, url, pin):
        return web.open(url + "/login", data=urllib.parse.urlencode({"pin": pin}).encode(), timeout=10)

    def picker(self, prepare=None, **kw):
        """Home -> Wi-Fi transfer without a network: the list of the networks in IWLIST."""
        def prep(s):
            scan_file(s)
            if prepare:
                prepare(s)
        s = self.session(env={"LECTIO_WIFI_PORT": "0", "LECTIO_WIFI_SCAN": "scan.txt"}, prepare=prep, **kw)
        s.press("ss" + "e")
        self.assertIn("[wifi scan]", s.lines)
        return s

    def test_senza_rete_cerca_le_reti_e_scrive_un_modello(self):
        """Senza .lectio/wifi.txt Lectio cerca le reti, le elenca per segnale e crea il file da riempire"""
        s = self.picker()
        self.assertIn("ssid=\npassword=\n", s.read(".lectio/wifi.txt") or "")
        self.assertFalse(any(l == "[wifi on]" for l in s.lines), "Wi-Fi acceso senza una rete")
        self.assert_golden(s.frame()[0], "wifi_scelta_rete")
        s.press("b")
        lines = s.read(".lectio/wifi.txt").splitlines()
        self.assertEqual(sum(l.startswith("ssid=") for l in lines), 1, "il modello si riscrive")
        self.assertIn("wifi: 3 networks in range", s.read(".lectio/log.txt"))

    def test_la_password_si_scrive_sul_kindle(self):
        """Scelta la rete, la password scritta col tastierino va in wifi.txt e il Kindle si collega"""
        s = self.picker()
        s.press("e")                           # Casa, the strongest
        keys = osk_keys("segreta123")
        s.press(keys[:-1])
        self.assert_golden(s.frame()[0], "wifi_tastiera")
        start = s.mark()
        s.send(keys[-1])                       # OK
        s.wait_line(lambda l: l.startswith("[wifi http "), start=start)
        text = s.read(".lectio/wifi.txt")
        self.assertIn("\nssid=Casa\npassword=segreta123\n", text)
        self.assertNotIn("segreta123", s.read(".lectio/log.txt"), "la password nel log")
        self.assertIn("wifi: connecting to Casa", s.read(".lectio/log.txt"))

    def test_una_password_corta_non_passa(self):
        """Una password di meno di 8 caratteri resta sul tastierino con l'avviso"""
        s = self.picker()
        s.press("e")
        s.press(osk_keys("abc"))
        self.assertNotIn("[wifi on]", s.lines)
        self.assertNotIn("password=abc", s.read(".lectio/wifi.txt"))
        s.press("p")                           # page back: one character less
        s.press("b")                           # Back: the list again
        s.press("b")                           # and Home
        self.assertIn("ssid=\npassword=\n", s.read(".lectio/wifi.txt"))

    def test_la_password_salvata_si_ritrova(self):
        """Tornando alla rete salvata il tastierino riparte dalla sua password, da correggere"""
        s = self.session(env={"LECTIO_WIFI_PORT": "0", "LECTIO_WIFI_SCAN": "scan.txt",
                              "LECTIO_WIFI_FAIL": "association"},
                         prepare=lambda s: (scan_file(s), s.write(".lectio/wifi.txt", WIFI_TXT)))
        s.press("ss" + "e")                    # Casa: wrong password, it says
        self.assertIn("[wifi off]", s.lines)
        s.press("e")                           # Networks
        self.assertIn("[wifi scan]", s.lines)
        s.press("e")                           # Casa again
        s.press("p")                           # the saved password, one character less
        start = s.mark()
        s.send(osk_keys("4", row=1, col=0))
        s.wait_line(lambda l: l == "[wifi on]", start=start)
        self.assertIn("password=segreta124\n", s.read(".lectio/wifi.txt"))

    def test_una_rete_aperta_si_salva_senza_password(self):
        """Una rete aperta si sceglie e si salva senza password, anche con lettere accentate"""
        s = self.picker()
        start = s.mark()
        s.send("ss" + "e")                     # Caffè Rossi
        s.wait_line(lambda l: l.startswith("[wifi http "), start=start)
        self.assertIn("\nssid=Caff\u00e8 Rossi\npassword=\n", s.read(".lectio/wifi.txt"))

    def test_una_rete_aziendale_non_si_puo_usare(self):
        """Una rete WEP o aziendale dice che non è supportata e torna all'elenco"""
        s = self.picker()
        s.press("s" + "e")                     # Ufficio (802.1x)
        s.press("e")                           # closes the box
        self.assertNotIn("[wifi on]", s.lines)
        self.assertIn("ssid=\n", s.read(".lectio/wifi.txt"))

    def test_una_rete_nascosta_si_scrive_a_mano(self):
        """Altra rete: il nome e poi la password; senza password è una rete aperta"""
        s = self.picker()
        s.press("sss" + "e")                   # Other network...
        s.press(osk_keys("bibl"))              # its name
        start = s.mark()
        s.send(osk_keys(""))                   # no password: OK at once
        s.wait_line(lambda l: l.startswith("[wifi http "), start=start)
        self.assertIn("\nssid=bibl\npassword=\n", s.read(".lectio/wifi.txt"))

    def test_menu_cambia_rete_e_spegne_il_wifi(self):
        """Dalla pagina pronta, Menu spegne il Wi-Fi e cerca un'altra rete"""
        s, url = self.open_transfer()
        start = s.mark()
        s.send("m")
        s.wait_line(lambda l: l == "[wifi off]", start=start)
        s.wait_line(lambda l: l == "[wifi scan]", start=start)
        s.wait_idle()
        s.press("b")                           # Home, nothing changed
        self.assertIn("ssid=Casa\n", s.read(".lectio/wifi.txt"))

    def test_rete_non_trovata(self):
        """Se la rete non risponde, la schermata lo dice e il Wi-Fi si spegne"""
        s = self.session(env={"LECTIO_WIFI_FAIL": "association"},
                         prepare=lambda s: s.write(".lectio/wifi.txt", WIFI_TXT))
        s.press("ss" + "e")
        self.assertIn("[wifi off]", s.lines)
        self.assert_golden(s.frame()[0], "wifi_rete_non_trovata")
        self.assertIn("wifi: failed at association", s.read(".lectio/log.txt"))

    def test_un_libro_arriva_e_uno_se_ne_va(self):
        """Dalla pagina web un libro arriva nella Libreria e un altro si elimina con la sua copertina"""
        s, url = self.open_transfer()
        page = self.web.open(url + "/", timeout=10).read().decode()
        self.assertIn("Il giardino.epub", page)
        epub = open(s.path(EPUB), "rb").read()  # a real EPUB, sent under another name
        boundary = "----e2e7MA4YWxkTrZu0gW"
        body = (("--%s\r\nContent-Disposition: form-data; name=\"book\"; filename=\"Nuovo arrivo.epub\"\r\n"
                 "Content-Type: application/epub+zip\r\n\r\n" % boundary).encode() + epub +
                ("\r\n--%s--\r\n" % boundary).encode())
        req = urllib.request.Request(url + "/upload", data=body,
                                     headers={"Content-Type": "multipart/form-data; boundary=" + boundary})
        answer = self.web.open(req, timeout=20)
        self.assertTrue(answer.url.endswith("/?added=1&skipped=0"), answer.url)
        self.assertEqual(open(s.path("books/Nuovo arrivo.epub"), "rb").read(), epub)
        self.assert_golden(s.frame()[0], "wifi_libro_ricevuto", ignore=[WIFI_URL, WIFI_PIN, WIFI_FREE_SPACE])
        covers = len(os.listdir(s.path(".lectio/covers")))
        req = urllib.request.Request(url + "/delete", data=urllib.parse.urlencode(
            {"name": "Il giardino.epub"}).encode())
        self.assertTrue(self.web.open(req, timeout=10).url.endswith("/?deleted=1"))
        self.assertFalse(os.path.exists(s.path(EPUB)))
        self.assertLess(len(os.listdir(s.path(".lectio/covers"))), covers, "la copertina è rimasta")
        start = s.mark()
        s.send("b")                            # Wi-Fi off, back to Home
        s.wait_line(lambda l: l == "[wifi off]", start=start)
        s.wait_idle()
        index = s.read(".lectio/library") or ""
        self.assertIn("books/Nuovo arrivo.epub", index)
        self.assertNotIn(EPUB, index)
        self.assertIn("wifi: off; 1 received, 1 deleted", s.read(".lectio/log.txt"))

    def test_la_pagina_regola_l_orologio(self):
        """La pagina manda ora e fuso del telefono: il Kindle li tiene sul disco e il log lo dice"""
        s, url = self.open_transfer()
        page = self.web.open(url + "/", timeout=10).read().decode()
        self.assertIn("x.open('POST','/time')", page)
        req = urllib.request.Request(url + "/time", data=urllib.parse.urlencode(
            {"t": "1765640000", "jan": "-60", "jul": "-120", "now": "-60", "tz": "Europe/Rome"}).encode())
        self.assertEqual(self.web.open(req, timeout=10).status, 204)
        self.assertEqual(s.read(".lectio/timezone"), "STD-1DST-2,M3.5.0/2,M10.5.0/3\n")
        self.assertEqual(s.read(".lectio/clock"), "1765640000\n")
        self.assertIn("clock: set by a browser to 1765640000", s.read(".lectio/log.txt"))

    def test_senza_pin_niente_libri(self):
        """Senza il PIN la pagina lo chiede e non mostra i libri; cinque errori la bloccano fino a un PIN nuovo"""
        s, url = self.open_transfer(login=False)
        stranger = self.browser()
        page = stranger.open(url + "/", timeout=10).read().decode()
        self.assertIn("Type the PIN shown on the Kindle", page)
        self.assertNotIn("Il giardino", page)
        pin = self.pin(s)
        wrong = "00000" if pin != "00000" else "11111"
        for i in range(5):
            answer = self.login(stranger, url, wrong)
        self.assertIn("Too many wrong PINs", answer.read().decode())
        self.assertIn("Press OK on the Kindle", self.login(stranger, url, pin).read().decode())
        self.assert_golden(s.frame()[0], "wifi_troppi_pin", ignore=[WIFI_URL, WIFI_FREE_SPACE])
        self.assertIn("wifi: wrong PIN typed (5 of 5); no more tries until a new PIN", s.read(".lectio/log.txt"))
        start = s.mark()
        s.send("e")                            # OK on the Kindle: a new PIN
        new = self.pin(s, start)
        page = self.login(stranger, url, new).read().decode()
        self.assertIn("Il giardino", page)
        self.assertIn("wifi: a browser typed the PIN", s.read(".lectio/log.txt"))

    def test_il_cavo_usb_spegne_il_wifi(self):
        """Collegando il cavo USB durante il trasferimento il Wi-Fi si spegne e arriva la schermata USB"""
        s, url = self.open_transfer()
        start = s.mark()
        open(os.path.join(s.dir, "usb_plugged"), "w").close()
        s.wait_line(lambda l: l == "[wifi off]", start=start)
        s.wait_line(lambda l: l == "[usb export]", start=start)
        os.remove(os.path.join(s.dir, "usb_plugged"))
        s.wait_line(lambda l: l == "[usb unexport]", start=start)
        s.wait_idle()


class Giochi(E2E):
    def test_sudoku_salva_la_partita(self):
        """Una partita a Sudoku iniziata e lasciata resta salvata"""
        s = self.session()
        s.press("sss" + "e")                   # Home: Library, Folders, Wi-Fi transfer, Games
        s.press("e")                           # Sudoku
        s.press("e")                           # the level offered (Medium)
        s.press("b")                           # back to Home
        self.assertIn("level 1", s.read(".lectio/sudoku") or "")


class Simulatore(E2E):
    def test_il_simulatore_sdl_disegna_come_il_backend_pc(self):
        """Il simulatore SDL e il backend PC disegnano la stessa pagina per gli stessi tasti"""
        if not os.path.exists(SIM_BIN):
            self.skipTest("build/lectio-sim-e2e mancante (serve SDL2)")
        keys = "eennm"                         # Library, the EPUB, two pages, the book menu
        s = self.session()
        s.press(keys)
        host_screen, _ = s.frame()
        work = tempfile.mkdtemp(prefix="lectio-sim-")
        self.addCleanup(shutil.rmtree, work, True)
        fixtures.make_drive(work)
        shot = os.path.join(work, "sim.pgm")
        env = dict(os.environ, SDL_VIDEODRIVER="dummy", LECTIO_SIM_KEYS=keys, LECTIO_SIM_SHOT=shot)
        r = subprocess.run([SIM_BIN], cwd=work, env=env, capture_output=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stdout.decode(errors="replace")[-800:])
        self.assertEqual(differing(host_screen, read_pgm(shot), level=0), 0.0)

    def test_il_simulatore_sdl_arriva_alla_libreria(self):
        """Il simulatore SDL, senza finestra, mostra la Libreria"""
        if not os.path.exists(SIM_BIN):
            self.skipTest("build/lectio-sim-e2e mancante (serve SDL2)")
        work = tempfile.mkdtemp(prefix="lectio-sim-")
        self.addCleanup(shutil.rmtree, work, True)
        fixtures.make_drive(work)
        shot = os.path.join(work, "sim.pgm")
        env = dict(os.environ, SDL_VIDEODRIVER="dummy", LECTIO_SIM_KEYS="e", LECTIO_SIM_SHOT=shot)
        r = subprocess.run([SIM_BIN], cwd=work, env=env, capture_output=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stdout.decode(errors="replace")[-800:])
        self.assert_golden(read_pgm(shot), "libreria_recenti")


class Descrizioni(unittest.TextTestResult):
    """Each test by its Italian description (the docstring)."""

    def getDescription(self, test):
        return test.shortDescription() or str(test)


if __name__ == "__main__":
    if not os.path.exists(HOST_BIN):
        sys.exit("build/lectio-e2e mancante: usa `make e2e`")
    runner = unittest.TextTestRunner(verbosity=2, resultclass=Descrizioni)
    result = runner.run(unittest.defaultTestLoader.loadTestsFromModule(sys.modules[__name__]))
    sys.exit(0 if result.wasSuccessful() else 1)
