"""Test books made on the fly, always the same bytes: an EPUB 2 with a cover and
a table of contents, a plain text, a two-page PDF, plus what the library must
skip (Kindle clippings, a system folder). Nothing here comes from a real drive."""

import os
import struct
import zipfile
import zlib

WORDS = ("lettura pagina carta inchiostro silenzio sera finestra parola capitolo "
         "lampada racconto mare vento strada libro voce").split()

# file times, so "Recent" (newest file first) is always the same order
MTIME = {"books/Il giardino.epub": 1_700_000_400,
         "books/Appunti di viaggio.pdf": 1_700_000_300,
         "books/Racconti/Una storia.txt": 1_700_000_200}


def prose(seed, words):
    return " ".join(WORDS[(seed * 7 + i * 3 + i // 5) % len(WORDS)] for i in range(words))


def png_gray(width, height, pixel):
    """An 8-bit grayscale PNG; pixel(x, y) -> 0..255."""
    rows = b"".join(b"\0" + bytes(pixel(x, y) for x in range(width)) for y in range(height))

    def chunk(kind, data):
        return (struct.pack(">I", len(data)) + kind + data +
                struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF))
    return (b"\x89PNG\r\n\x1a\n" +
            chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


def cover_pixel(x, y):
    """A framed cover with a dark band, so it is recognisable in a screenshot."""
    if x < 12 or y < 12 or x >= 288 or y >= 388:
        return 30
    if 150 <= y < 230:
        return 60
    return 200 + (x + y) % 40


def write_zip(path, entries):
    """EPUB: the mimetype first and stored, the rest deflated, fixed dates."""
    with zipfile.ZipFile(path, "w") as z:
        for i, (name, data) in enumerate(entries):
            info = zipfile.ZipInfo(name, date_time=(2024, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_STORED if i == 0 else zipfile.ZIP_DEFLATED
            z.writestr(info, data)


def epub(path, title, author, chapters=4, paragraphs=24):
    ids = [f"c{i + 1}" for i in range(chapters)]
    manifest = "".join(f'<item id="{c}" href="text/{c}.xhtml" media-type="application/xhtml+xml"/>'
                       for c in ids)
    spine = "".join(f'<itemref idref="{c}"/>' for c in ids)
    opf = f"""<?xml version="1.0" encoding="utf-8"?>
<package xmlns="http://www.idpf.org/2007/opf" version="2.0" unique-identifier="id">
<metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
<dc:title>{title}</dc:title><dc:creator>{author}</dc:creator><dc:language>it</dc:language>
<dc:identifier id="id">lectio-test-{zlib.crc32(title.encode()) % 1000}</dc:identifier>
<meta name="cover" content="cover-img"/></metadata>
<manifest><item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>
<item id="cover-img" href="images/cover.png" media-type="image/png"/>{manifest}</manifest>
<spine toc="ncx">{spine}</spine></package>"""
    points = "".join(f'<navPoint id="n{i}" playOrder="{i + 1}"><navLabel><text>Capitolo {i + 1}</text>'
                     f'</navLabel><content src="text/{c}.xhtml"/></navPoint>' for i, c in enumerate(ids))
    ncx = f"""<?xml version="1.0" encoding="utf-8"?>
<ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1"><head/>
<docTitle><text>{title}</text></docTitle><navMap>{points}</navMap></ncx>"""
    entries = [("mimetype", "application/epub+zip"),
               ("META-INF/container.xml",
                '<?xml version="1.0"?><container version="1.0" '
                'xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles>'
                '<rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/>'
                "</rootfiles></container>"),
               ("OEBPS/content.opf", opf), ("OEBPS/toc.ncx", ncx),
               ("OEBPS/images/cover.png", png_gray(300, 400, cover_pixel))]
    for i, c in enumerate(ids):
        body = "".join(f"<p>{prose(i * 100 + p, 70)}.</p>" for p in range(paragraphs))
        entries.append((f"OEBPS/text/{c}.xhtml",
                        f'<?xml version="1.0" encoding="utf-8"?><html xmlns="http://www.w3.org/1999/xhtml">'
                        f"<head><title>Capitolo {i + 1}</title></head><body><h1>Capitolo {i + 1}</h1>"
                        f"{body}</body></html>"))
    write_zip(path, entries)


def pdf(path, pages=2):
    """A small PDF written by hand: Helvetica text, one page per heading."""
    objs = []
    kids = " ".join(f"{3 + 2 * i} 0 R" for i in range(pages))
    objs.append("<< /Type /Catalog /Pages 2 0 R >>")
    objs.append(f"<< /Type /Pages /Kids [{kids}] /Count {pages} >>")
    for i in range(pages):
        lines = [f"BT /F1 28 Tf 72 720 Td (Appunti, pagina {i + 1}) Tj ET"]
        for k in range(22):
            lines.append(f"BT /F1 13 Tf 72 {680 - k * 26} Td ({prose(i * 50 + k, 9)}) Tj ET")
        stream = "\n".join(lines)
        objs.append(f"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] "
                    f"/Resources << /Font << /F1 {3 + 2 * pages} 0 R >> >> /Contents {4 + 2 * i} 0 R >>")
        objs.append(f"<< /Length {len(stream)} >>\nstream\n{stream}\nendstream")
    objs.append("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>")
    out = bytearray(b"%PDF-1.4\n")
    offsets = []
    for n, body in enumerate(objs, 1):
        offsets.append(len(out))
        out += f"{n} 0 obj\n{body}\nendobj\n".encode("latin-1")
    xref = len(out)
    out += f"xref\n0 {len(objs) + 1}\n0000000000 65535 f \n".encode()
    out += "".join(f"{o:010d} 00000 n \n" for o in offsets).encode()
    out += f"trailer\n<< /Size {len(objs) + 1} /Root 1 0 R >>\nstartxref\n{xref}\n%%EOF\n".encode()
    with open(path, "wb") as f:
        f.write(out)


def text(path, paragraphs=60):
    with open(path, "w", encoding="utf-8") as f:
        f.write("Una storia\n\n" + "\n\n".join(prose(p, 80) + "." for p in range(paragraphs)))


def make_drive(root):
    """root/us: the Kindle drive with three books, the things to skip, a battery."""
    us = os.path.join(root, "us")
    for d in ("books/Racconti", "system", ".battery"):
        os.makedirs(os.path.join(us, d), exist_ok=True)
    epub(os.path.join(us, "books/Il giardino.epub"), "Il giardino", "Anna Verdi")
    pdf(os.path.join(us, "books/Appunti di viaggio.pdf"))
    text(os.path.join(us, "books/Racconti/Una storia.txt"))
    text(os.path.join(us, "My Clippings.txt"), 2)          # Kindle clippings: not a book
    text(os.path.join(us, "system/indice.txt"), 2)         # system folder: skipped
    for name, value in (("battery_capacity", "85"), ("battery_mAH", "784"), ("battery_current", "-60")):
        with open(os.path.join(us, ".battery", name), "w") as f:
            f.write(value + "\n")
    for rel, t in MTIME.items():
        os.utime(os.path.join(us, rel), (t, t))
    return us


def epub_notes(path, title="Con le note", author="Lia Neri"):
    """An EPUB whose first chapter points to two notes at the end of the book,
    as many novels do: <a href="notes.xhtml#n1">."""
    body1 = (f"<p>{prose(1, 30)} <a id=\"r1\" href=\"notes.xhtml#n1\">[1]</a> {prose(2, 20)}.</p>"
             f"<p>{prose(3, 40)} <a id=\"r2\" href=\"notes.xhtml#n2\">[2]</a> {prose(4, 25)}.</p>"
             + "".join(f"<p>{prose(10 + p, 60)}.</p>" for p in range(8)))
    filler = "".join(f"<p>{prose(40 + p, 70)}.</p>" for p in range(20))
    notes = ("<h2>Note</h2>"
             f"<p id=\"n1\"><a href=\"c1.xhtml#r1\">[1]</a> La prima nota spiega {prose(7, 12)}.</p>"
             f"<p id=\"n2\"><a href=\"c1.xhtml#r2\">[2]</a> La seconda nota aggiunge {prose(8, 12)}.</p>")
    chapters = [("c1", "Capitolo 1", body1), ("c2", "Capitolo 2", filler), ("notes", "Note", notes)]
    manifest = "".join(f'<item id="{c}" href="{c}.xhtml" media-type="application/xhtml+xml"/>' for c, _, _ in chapters)
    spine = "".join(f'<itemref idref="{c}"/>' for c, _, _ in chapters)
    opf = f"""<?xml version="1.0" encoding="utf-8"?>
<package xmlns="http://www.idpf.org/2007/opf" version="2.0" unique-identifier="id">
<metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:title>{title}</dc:title><dc:creator>{author}</dc:creator>
<dc:language>it</dc:language><dc:identifier id="id">lectio-note</dc:identifier></metadata>
<manifest>{manifest}</manifest><spine>{spine}</spine></package>"""
    entries = [("mimetype", "application/epub+zip"),
               ("META-INF/container.xml",
                '<?xml version="1.0"?><container version="1.0" '
                'xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles>'
                '<rootfile full-path="content.opf" media-type="application/oebps-package+xml"/>'
                "</rootfiles></container>"),
               ("content.opf", opf)]
    for c, head, body in chapters:
        entries.append((f"{c}.xhtml", f'<?xml version="1.0" encoding="utf-8"?><html xmlns="http://www.w3.org/1999/xhtml">'
                                      f"<head><title>{head}</title></head><body><h1>{head}</h1>{body}</body></html>"))
    write_zip(path, entries)
    os.utime(path, (1_700_000_900, 1_700_000_900))    # the newest: first in Recent
