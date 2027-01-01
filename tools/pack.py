#!/usr/bin/env python3
"""Pack the KJV selection into one data file for the radio.

Usage: python3 tools/pack.py SRC OUT [--ref REF] [--books Proverbs,Psalms | --books nt]

SRC is a clone of https://github.com/aruljohn/Bible-kjv (public-domain KJV, one
JSON file per book). OUT is the data file. REF, if given, gets the plain text
stream, for tests. --books names the books, in order (default: Proverbs); nt is
the New Testament.

The text stream is every verse as "N TEXT\\n"
(N is the verse number), in capitals, chapter after chapter. It is cut into
4096-byte blocks, each a raw deflate stream of its own, so the radio can open
any block alone.

File layout, all numbers little-endian:
  0   "KJVB"
  4   u8  version (2)
  5   u8  number of books
  6   u16 number of chapters
  8   u16 number of blocks
  10  u16 block size (4096)
  12  u32 length of the text stream
  16  u32 length of this file
  20  u16 number of verses
  22  u16 0
  24  books:    per book  char name[16] (NUL padded), u16 first chapter index, u8 chapters, u8 0
      chapters: (chapters + 1) x { u32 offset in the text stream, u16 index of its first verse }
      verses:   verses x u16  where each verse starts, counted from its chapter's start
      blocks:   (blocks + 1) x u32  offset of each block in this file
      the blocks
"""
import json
import os
import struct
import sys
import zlib

BLOCK = 4096
NEW_TESTAMENT = [
    "Matthew", "Mark", "Luke", "John", "Acts", "Romans", "1 Corinthians", "2 Corinthians",
    "Galatians", "Ephesians", "Philippians", "Colossians", "1 Thessalonians", "2 Thessalonians",
    "1 Timothy", "2 Timothy", "Titus", "Philemon", "Hebrews", "James", "1 Peter", "2 Peter",
    "1 John", "2 John", "3 John", "Jude", "Revelation",
]


def main():
    args = sys.argv[1:]
    ref = None
    if "--ref" in args:
        i = args.index("--ref")
        ref = args[i + 1]
        del args[i:i + 2]
    books_arg = "Proverbs"
    if "--books" in args:
        i = args.index("--books")
        books_arg = args[i + 1]
        del args[i:i + 2]
    if len(args) != 2:
        sys.exit(__doc__)
    src, out = args
    BOOKS = NEW_TESTAMENT if books_arg == "nt" else [b.strip() for b in books_arg.split(",")]

    text = bytearray()
    books = b""
    chapters = []   # (offset in the text, index of the first verse)
    verses = []     # offset of each verse from its chapter's start
    for name in BOOKS:
        with open(os.path.join(src, name.replace(" ", "") + ".json"), encoding="utf-8") as f:
            book = json.load(f)
        upper = name.upper().encode("ascii")
        assert len(upper) < 16, name
        books += struct.pack("<16sHBB", upper, len(chapters), len(book["chapters"]), 0)
        for chapter in book["chapters"]:
            start = len(text)
            chapters.append((start, len(verses)))
            for n, verse in enumerate(chapter["verses"], 1):
                assert int(verse["verse"]) == n, (name, chapter["chapter"], verse["verse"])
                verses.append(len(text) - start)
                words = verse["text"].replace("\u2019", "'").upper().split()  # the source's only non-ASCII sign
                line = "%d %s\n" % (n, " ".join(words))
                text += line.encode("ascii")  # stops at any other sign the radio's font may lack
            assert len(text) - start < 65536
    chapters.append((len(text), len(verses)))

    blocks = []
    for i in range(0, len(text), BLOCK):
        c = zlib.compressobj(9, zlib.DEFLATED, -12)  # raw deflate, 4 KB window
        blocks.append(c.compress(bytes(text[i:i + BLOCK])) + c.flush())

    head_len = 24 + len(books) + 6 * len(chapters) + 2 * len(verses) + 4 * (len(blocks) + 1)
    offsets = [head_len]
    for b in blocks:
        offsets.append(offsets[-1] + len(b))
    data = struct.pack("<4sBBHHHIIHH", b"KJVB", 2, len(BOOKS), len(chapters) - 1, len(blocks), BLOCK,
                       len(text), offsets[-1], len(verses), 0)
    data += books
    data += b"".join(struct.pack("<IH", o, v) for o, v in chapters)
    data += struct.pack("<%dH" % len(verses), *verses)
    data += struct.pack("<%dI" % len(offsets), *offsets)
    data += b"".join(blocks)
    assert len(data) == offsets[-1]

    with open(out, "wb") as f:
        f.write(data)
    if ref:
        with open(ref, "wb") as f:
            f.write(text)
    print("books %d, chapters %d, verses %d, text %d bytes, blocks %d, file %d bytes (%.0f KB)"
          % (len(BOOKS), len(chapters) - 1, len(verses), len(text), len(blocks), len(data), len(data) / 1024))


if __name__ == "__main__":
    main()
