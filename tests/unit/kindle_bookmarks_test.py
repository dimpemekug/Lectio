"""The import of the Kindle's own bookmarks (scripts/kindle_bookmarks.py), on books
and drives made here: a small MOBI, its EPUB and a clippings file."""
import os
import shutil
import struct
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "scripts"))
import kindle_bookmarks as kb  # noqa: E402

CHAPTERS = [
    "<h1>Uno</h1><p>" + "Il vento soffiava sulla collina mentre Anna guardava il mare lontano. " * 30 + "</p>",
    "<h1>Due</h1><p>" + "La biblioteca era silenziosa e piena di polvere antica. " * 30 +
    "Proprio qui Marco trovò la lettera nascosta dietro il terzo scaffale di legno scuro. " +
    "Poi tutto tornò tranquillo come prima nella grande sala. " * 30 + "</p>",
]


def make_mobi(path, title, markup, compress=False):
    """A PalmDB with one text record (uncompressed, or PalmDOC with literals only) and a
    MOBI header carrying the full title, UTF-8."""
    text = markup.encode("utf-8")
    body = bytes(text) if not compress else b"".join(
        bytes([min(8, len(text) - i)]) + text[i:i + 8] for i in range(0, len(text), 8))
    mobi = bytearray(232)
    mobi[0:4] = b"MOBI"
    struct.pack_into(">I", mobi, 4, 232)
    struct.pack_into(">I", mobi, 12, 65001)
    name = title.encode("utf-8")
    r0 = bytearray(struct.pack(">HHIHHHH", 2 if compress else 1, 0, len(text), 1, 4096, 0, 0) + bytes(mobi))
    struct.pack_into(">II", r0, 84, len(r0), len(name))
    r0 += name
    header = bytearray(78)
    struct.pack_into(">H", header, 76, 2)
    start = 78 + 16 + 2
    offsets = [start, start + len(r0)]
    table = b"".join(struct.pack(">II", o, i) for i, o in enumerate(offsets))
    with open(path, "wb") as f:
        f.write(bytes(header) + table + b"\0\0" + bytes(r0) + body)


def make_epub(path, chapters):
    with zipfile.ZipFile(path, "w") as z:
        z.writestr("mimetype", "application/epub+zip")
        z.writestr("META-INF/container.xml",
                   '<?xml version="1.0"?><container xmlns="urn:oasis:names:tc:opendocument:xmlns:container">'
                   '<rootfiles><rootfile full-path="OEBPS/content.opf"/></rootfiles></container>')
        items = "".join('<item id="c%d" href="c%d.xhtml"/>' % (i, i) for i in range(len(chapters)))
        refs = "".join('<itemref idref="c%d"/>' % i for i in range(len(chapters)))
        z.writestr("OEBPS/content.opf",
                   '<package xmlns="http://www.idpf.org/2007/opf"><manifest>%s</manifest>'
                   '<spine>%s</spine></package>' % (items, refs))
        for i, c in enumerate(chapters):
            z.writestr("OEBPS/c%d.xhtml" % i, "<html><body>%s</body></html>" % c)


class Ritagli(unittest.TestCase):
    def test_si_leggono_i_segnalibri_italiani_e_inglesi(self):
        """Dai ritagli si prendono solo i segnalibri, in italiano o in inglese, con titolo e autore"""
        text = ("﻿La biblioteca (Glenn Cooper)\r\n- Segnalibro Pos. 531  | Aggiunto il domenica 3 luglio 16\r\n"
                "\r\n\r\n==========\r\nUn libro\r\n- La tua evidenziazione Pos. 10-12 | Aggiunto il ...\r\n\r\n"
                "Una frase.\r\n==========\r\nA Book (Ann Lee)\r\n- Your Bookmark on Location 77 | Added on Sunday\r\n"
                "\r\n\r\n==========\r\n")
        self.assertEqual(kb.clipping_bookmarks(text),
                         [("La biblioteca", "Glenn Cooper", 531), ("A Book", "Ann Lee", 77)])


class Mobi(unittest.TestCase):
    def test_palmdoc(self):
        """La decompressione PalmDOC: lettere, gruppi letterali, coppie con lo spazio, rimandi indietro"""
        self.assertEqual(kb.palmdoc_decompress(b"ab"), b"ab")
        self.assertEqual(kb.palmdoc_decompress(b"\x02\xc3\xa8x"), b"\xc3\xa8x")       # literal bytes
        self.assertEqual(kb.palmdoc_decompress(b"a\xe2"), b"a b")                     # space + 'b'
        # "abcabc": "abc", then back 3, length 3: pair 0x80 | (3 << 3) | (3 - 3)
        pair = 0x8000 | (3 << 3) | 0
        self.assertEqual(kb.palmdoc_decompress(b"abc" + struct.pack(">H", pair)), b"abcabc")

    def test_un_mobi_si_legge_compresso_o_no(self):
        """Di un MOBI si leggono titolo e testo, compresso o no; uno con DRM è rifiutato"""
        d = tempfile.mkdtemp()
        try:
            for compress in (False, True):
                p = os.path.join(d, "b.mobi")
                make_mobi(p, "La biblioteca", "<p>Città di prova</p>", compress)
                title, text, enc = kb.mobi_book(p)
                self.assertEqual((title, text.decode(enc)), ("La biblioteca", "<p>Città di prova</p>"))
            data = bytearray(open(p, "rb").read())
            r0 = struct.unpack(">I", data[78:82])[0]
            struct.pack_into(">H", data, r0 + 12, 2)          # encrypted
            open(p, "wb").write(data)
            with self.assertRaises(ValueError):
                kb.mobi_book(p)
        finally:
            shutil.rmtree(d)


class Posizioni(unittest.TestCase):
    def test_il_testo_si_ritrova_nel_capitolo_giusto(self):
        """Le parole a una posizione del MOBI si ritrovano nell'EPUB: capitolo e punto"""
        markup = "".join(CHAPTERS)
        at = markup.index("Proprio qui Marco")
        loc = at // kb.LOCATION_BYTES + 1
        words = kb.mobi_words_at(markup.encode(), "utf-8", loc)
        d = tempfile.mkdtemp()
        try:
            p = os.path.join(d, "b.epub")
            make_epub(p, CHAPTERS)
            chapter, frac, whole = kb.find_place(kb.epub_chapters(p), words)
            self.assertEqual(chapter, 1)
            self.assertTrue(0.3 < frac < 0.6, frac)
            self.assertTrue(0.6 < whole < 0.85, whole)
        finally:
            shutil.rmtree(d)

    def test_testo_assente(self):
        """Parole che nell'EPUB non ci sono non danno nessun posto"""
        self.assertIsNone(kb.find_place([kb.plain(c) for c in CHAPTERS],
                                        "parole che in questo libro non compaiono mai da nessuna parte"))


class FileDeiSegnalibri(unittest.TestCase):
    def test_si_aggiungono_in_ordine_senza_doppioni(self):
        """I nuovi segnalibri vanno in ordine tra quelli che c'erano; uno nello stesso punto si salta"""
        old = [(2, 0.0, 0, "Start"), (5, 0.5, 40, "Cinque")]
        new = [(2, 0.001, 0, "Kindle, pos. 3"), (3, 0.25, 20, "Kindle, pos. 900")]
        self.assertEqual(kb.add_marks(old, new),
                         [(2, 0.0, 0, "Start"), (3, 0.25, 20, "Kindle, pos. 900"), (5, 0.5, 40, "Cinque")])
        many = [(c, 0.0, c, "x") for c in range(60)]
        self.assertEqual(len(kb.add_marks([], many)), kb.BOOKMARK_MAX)

    def test_il_file_si_rilegge_uguale(self):
        """Il file .lectio/bookmarks scritto dallo script ha il formato di Lectio e si rilegge uguale"""
        d = tempfile.mkdtemp()
        try:
            p = os.path.join(d, "bookmarks")
            open(p, "w").write("books/A.epub\t2|0.00000|0|Start\nbooks/B.epub\t1|0.50000|30|Due|tre\n")
            rec = kb.read_records(p)
            self.assertEqual(rec["books/B.epub"], [(1, 0.5, 30, "Due|tre")])
            kb.write_records(p, rec)
            self.assertEqual(open(p).read(), "books/A.epub\t2|0.00000|0|Start\nbooks/B.epub\t1|0.50000|30|Due|tre\n")
        finally:
            shutil.rmtree(d)


class TuttoInsieme(unittest.TestCase):
    def test_da_un_disco_kindle(self):
        """Ritagli, MOBI ed EPUB di un disco: il segnalibro arriva in .lectio/bookmarks, i ritagli restano"""
        d = tempfile.mkdtemp()
        try:
            drive, mobis = os.path.join(d, "Kindle"), os.path.join(d, "mobi")
            for sub in ("documents", "books", ".lectio"):
                os.makedirs(os.path.join(drive, sub))
            os.makedirs(mobis)
            markup = "".join(CHAPTERS)
            loc = markup.index("Proprio qui Marco") // kb.LOCATION_BYTES + 1
            make_mobi(os.path.join(mobis, "Glenn Cooper - La biblioteca.mobi"), "La biblioteca", markup, True)
            make_epub(os.path.join(drive, "books", "Glenn Cooper - La biblioteca.epub"), CHAPTERS)
            clips = ("﻿La biblioteca (Glenn Cooper)\r\n- Segnalibro Pos. %d  | Aggiunto il domenica\r\n"
                     "\r\n\r\n==========\r\nAltro libro (X)\r\n- Segnalibro Pos. 5  | Aggiunto il lunedì\r\n"
                     "\r\n\r\n==========\r\n" % loc)
            open(os.path.join(drive, "documents", "I miei ritagli.txt"), "wb").write(clips.encode("utf-8"))
            logged = []
            self.assertEqual(kb.main(["x", drive, mobis]), 0)  # first only what it would do
            self.assertFalse(os.path.exists(os.path.join(drive, ".lectio", "bookmarks")))
            found = kb.plan(drive, mobis, log=logged.append)
            self.assertEqual(list(found), ["books/Glenn Cooper - La biblioteca.epub"])
            self.assertTrue(any("Altro libro" in l and "no MOBI" in l for l in logged), logged)
            kb.main(["x", drive, mobis, "--write"])
            rec = kb.read_records(os.path.join(drive, ".lectio", "bookmarks"))
            marks = rec["books/Glenn Cooper - La biblioteca.epub"]
            self.assertEqual(len(marks), 1)
            self.assertEqual(marks[0][0], 1)
            self.assertEqual(marks[0][3], "Kindle, pos. %d" % loc)
            self.assertEqual(open(os.path.join(drive, "documents", "I miei ritagli.txt"), "rb").read(),
                             clips.encode("utf-8"))
            kb.main(["x", drive, mobis, "--write"])          # again: nothing doubled
            rec = kb.read_records(os.path.join(drive, ".lectio", "bookmarks"))
            self.assertEqual(len(rec["books/Glenn Cooper - La biblioteca.epub"]), 1)
        finally:
            shutil.rmtree(d)


if __name__ == "__main__":
    unittest.main(verbosity=2)
