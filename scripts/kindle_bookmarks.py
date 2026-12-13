#!/usr/bin/env python3
"""Bring the bookmarks of Amazon's Kindle software into Lectio.

The Kindle kept them in its clippings file ("I miei ritagli.txt", "My Clippings.txt")
as "Pos. 3120": a Kindle location, about every 150 bytes of the book's MOBI text.
Lectio opens the EPUB of the same book and keeps a bookmark as a chapter (a spine
item) and a fraction of it. For each bookmark this script reads the text at that
location in the MOBI, finds the same words in the EPUB and writes the bookmark to
.lectio/bookmarks, next to the ones already there. The clippings file is not touched.

    python3 -I scripts/kindle_bookmarks.py KINDLE_DRIVE MOBI_FOLDER [--write]

KINDLE_DRIVE is the mounted drive (/Volumes/Kindle), MOBI_FOLDER where the books'
MOBI files are. Without --write it only says what it would do.
Tests: tests/unit/kindle_bookmarks_test.py.
"""
import html
import os
import re
import struct
import sys
import zipfile
import posixpath
import xml.etree.ElementTree as ET

LOCATION_BYTES = 150                           # one Kindle location
SNIPPET = 60                                   # characters looked for in the EPUB
BOOKMARK_MAX = 40                              # config.h
CLIPPINGS = ("I miei ritagli.txt", "My Clippings.txt")


# ---- the clippings file -------------------------------------------------------------

BOOKMARK_LINE = re.compile(r"^- (?:Segnalibro|Your Bookmark)\b.*?\b(?:Pos\.|Location|on Location)\s*(\d+)")


def clipping_bookmarks(text):
    """[(title, author, location)] of the bookmarks in a clippings file, in order."""
    out = []
    for entry in text.lstrip("﻿").split("=========="):
        lines = [l.strip() for l in entry.strip().splitlines()]
        if len(lines) < 2:
            continue
        m = BOOKMARK_LINE.match(lines[1])
        if not m:
            continue
        head = lines[0].lstrip("﻿")
        a = re.match(r"^(.*) \(([^()]*)\)$", head)
        title, author = (a.group(1), a.group(2)) if a else (head, "")
        out.append((title, author, int(m.group(1))))
    return out


# ---- MOBI ------------------------------------------------------------------------------

def palmdoc_decompress(data):
    """PalmDOC (LZ77) record, as in MOBI files with compression 2."""
    out = bytearray()
    i = 0
    while i < len(data):
        c = data[i]
        i += 1
        if c == 0 or 0x09 <= c <= 0x7F:
            out.append(c)
        elif 0x01 <= c <= 0x08:
            out += data[i:i + c]
            i += c
        elif 0x80 <= c <= 0xBF:
            if i >= len(data):
                break
            pair = (c << 8) | data[i]
            i += 1
            dist, n = (pair >> 3) & 0x7FF, (pair & 7) + 3
            for _ in range(n):
                out.append(out[-dist] if dist <= len(out) else 0x20)
        else:
            out += b" " + bytes([c ^ 0x80])
    return bytes(out)


def trailing_size(record, flags):
    """Bytes of trailing entries at the end of a text record (MOBI extra data flags)."""
    size = 0
    for bit in range(15, 0, -1):
        if flags & (1 << bit):
            n, shift, pos = 0, 0, len(record) - size
            while pos > 0:                     # a backward variable-width integer
                pos -= 1
                b = record[pos]
                n |= (b & 0x7F) << shift
                shift += 7
                if b & 0x80 or shift >= 28:
                    break
            size += n
    if flags & 1:
        size += (record[len(record) - size - 1] & 3) + 1
    return size


def mobi_book(path):
    """(full title, text as bytes, encoding) of an unencrypted MOBI or AZW file."""
    with open(path, "rb") as f:
        data = f.read()
    count = struct.unpack(">H", data[76:78])[0]
    offsets = [struct.unpack(">I", data[78 + 8 * i:82 + 8 * i])[0] for i in range(count)] + [len(data)]
    r0 = data[offsets[0]:offsets[1]]
    comp, _, text_len, nrec = struct.unpack(">HHIH", r0[:10])
    if struct.unpack(">H", r0[12:14])[0]:
        raise ValueError("encrypted (DRM)")
    if comp not in (1, 2):
        raise ValueError("compression %d not supported" % comp)
    title, encoding, flags = os.path.basename(path), "cp1252", 0
    if r0[16:20] == b"MOBI":
        mlen = struct.unpack(">I", r0[20:24])[0]
        encoding = "utf-8" if struct.unpack(">I", r0[28:32])[0] == 65001 else "cp1252"
        name_off, name_len = struct.unpack(">II", r0[84:92])
        title = r0[name_off:name_off + name_len].decode(encoding, "replace")
        if mlen >= 0xE4:
            flags = struct.unpack(">H", r0[16 + 0xE2:16 + 0xE4])[0]
    text = bytearray()
    for i in range(1, nrec + 1):
        rec = data[offsets[i]:offsets[i + 1]]
        rec = rec[:len(rec) - trailing_size(rec, flags)]
        text += palmdoc_decompress(rec) if comp == 2 else rec
    return title, bytes(text[:text_len]), encoding


def plain(markup):
    """The words of some HTML: no tags, entities read, one space between words."""
    markup = re.sub(r"(?is)<(script|style|head)\b.*?</\1>", " ", markup)
    return re.sub(r"\s+", " ", html.unescape(re.sub(r"<[^>]*>", " ", markup))).strip()


def mobi_words_at(text, encoding, location):
    """The words of the book from Kindle location on."""
    start = max(0, (location - 1) * LOCATION_BYTES)
    piece = text[start:start + 4000].decode(encoding, "replace")
    gt, lt = piece.find(">"), piece.find("<")
    if gt >= 0 and (lt < 0 or gt < lt):           # it starts inside a tag: from its end
        piece = piece[gt + 1:]
    return plain(piece)


# ---- EPUB -------------------------------------------------------------------------------

def epub_chapters(path):
    """The words of each spine item, in order: Lectio's (MuPDF's) chapters."""
    z = zipfile.ZipFile(path)
    container = ET.fromstring(z.read("META-INF/container.xml"))
    opf_path = container.find(".//{*}rootfile").get("full-path")
    opf = ET.fromstring(z.read(opf_path))
    base = posixpath.dirname(opf_path)
    items = {i.get("id"): i.get("href") for i in opf.iter("{http://www.idpf.org/2007/opf}item")}
    chapters = []
    for ref in opf.iter("{http://www.idpf.org/2007/opf}itemref"):
        href = items.get(ref.get("idref"))
        if not href:
            continue
        name = posixpath.normpath(posixpath.join(base, href.split("#")[0]))
        try:
            chapters.append(plain(z.read(name).decode("utf-8", "replace")))
        except KeyError:
            continue
    return chapters


def norm(s):
    return re.sub(r"[^\w]+", " ", s.lower()).strip()


def find_place(chapters, words):
    """(chapter, fraction of it, fraction of the book) where words start; None if not found.
    The words are tried from several starting points, in case the first were cut or are
    found in more than one place."""
    normed = [norm(c) for c in chapters]
    total = sum(len(c) for c in normed) or 1
    w = norm(words).split(" ")
    for skip in range(0, min(len(w), 60), 3):      # a location starts up to 150 bytes early
        snippet = " ".join(w[skip:skip + 10])
        if len(snippet) < 25:
            break
        hits = [(c, normed[c].find(snippet)) for c in range(len(normed)) if snippet in normed[c]]
        if len(hits) == 1 and normed[hits[0][0]].count(snippet) == 1:   # only where it is once
            c, at = hits[0]
            before = sum(len(x) for x in normed[:c]) + at
            return c, at / max(len(normed[c]), 1), before / total
    return None


# ---- Lectio's bookmarks file -----------------------------------------------------------

def read_records(path):
    """{book: [mark, ...]} of .lectio/bookmarks; a mark is (chapter, frac, percent, label)."""
    records = {}
    if not os.path.exists(path):
        return records
    with open(path, encoding="utf-8") as f:
        lines = f.read().splitlines()
    for line in lines:
        book, _, rest = line.partition("\t")
        marks = []
        for entry in rest.split("\t"):
            m = re.match(r"^(-?\d+)\|([-\d.]+)\|(-?\d+)\|(.*)$", entry)
            if m:
                marks.append((int(m.group(1)), float(m.group(2)), int(m.group(3)), m.group(4)))
        records[book] = marks
    return records


def write_records(path, records):
    with open(path + ".tmp", "w", encoding="utf-8") as f:
        for book, marks in records.items():
            if marks:
                f.write(book + "\t" + "\t".join("%d|%.5f|%d|%s" % m for m in marks) + "\n")
    os.replace(path + ".tmp", path)


def add_marks(old, new):
    """old and new together, by place; a new one on the same spot as another is left out."""
    out = list(old)
    for m in new:
        if not any(o[0] == m[0] and abs(o[1] - m[1]) < 0.002 for o in out):
            out.append(m)
    out.sort(key=lambda m: (m[0], m[1]))
    return out[:BOOKMARK_MAX]


# ---- the whole -----------------------------------------------------------------------------

def same_title(a, b):
    return norm(a) == norm(b)


def plan(drive, mobi_dir, log=print):
    """{book: [new marks]} for the drive, from the clippings and the MOBI files."""
    clips = []
    for name in CLIPPINGS:
        p = os.path.join(drive, "documents", name)
        if os.path.exists(p):
            with open(p, encoding="utf-8-sig", errors="replace") as f:
                clips += clipping_bookmarks(f.read())
    mobis = {}
    for f in sorted(os.listdir(mobi_dir)):
        if f.lower().endswith((".mobi", ".azw", ".prc")) and not f.startswith("._"):
            try:
                mobis[f] = mobi_book(os.path.join(mobi_dir, f))
            except (ValueError, struct.error, IndexError) as e:
                log("  skipped %s: %s" % (f, e))
    epubs = []
    for root, dirs, files in os.walk(drive):
        dirs[:] = [d for d in dirs if not d.startswith(".")]
        epubs += [os.path.join(root, f) for f in files if f.lower().endswith(".epub") and not f.startswith("._")]
    result = {}
    for title, author, loc in clips:
        mobi = next((m for f, m in mobis.items() if same_title(m[0], title)), None)
        if not mobi:
            log("  %s, pos. %d: no MOBI with that title" % (title, loc))
            continue
        stem = os.path.splitext(next(f for f, m in mobis.items() if m is mobi))[0]
        epub = next((e for e in epubs if same_title(os.path.splitext(os.path.basename(e))[0], stem)), None)
        if not epub:
            log("  %s, pos. %d: no EPUB named like %s" % (title, loc, stem))
            continue
        words = mobi_words_at(mobi[1], mobi[2], loc)
        place = find_place(epub_chapters(epub), words)
        book = os.path.relpath(epub, drive)
        if not place:
            log("  %s, pos. %d: the text was not found in the EPUB (%r)" % (title, loc, words[:SNIPPET]))
            continue
        c, frac, whole = place
        log("  %s, pos. %d -> chapter %d at %.0f%% (%d%% of the book): %s" %
            (title, loc, c, frac * 100, whole * 100, words[:SNIPPET]))
        result.setdefault(book, []).append((c, frac, int(whole * 100), "Kindle, pos. %d" % loc))
    return result


def main(argv):
    if len(argv) < 3:
        print(__doc__.strip().split("\n\n")[1])
        return 2
    drive, mobi_dir, write = argv[1], argv[2], "--write" in argv
    found = plan(drive, mobi_dir)
    path = os.path.join(drive, ".lectio", "bookmarks")
    records = read_records(path)
    n = 0
    for book, marks in found.items():
        before = len(records.get(book, []))
        records[book] = add_marks(records.get(book, []), marks)
        n += len(records[book]) - before
    print("%d bookmarks to add in %d books" % (n, len(found)))
    if write and n:
        write_records(path, records)
        print("written to %s" % path)
    elif not write:
        print("(nothing written: add --write)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
