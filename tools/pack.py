#!/usr/bin/env python3
"""Pack the KJV selection into one data file for the radio.

Usage: python3 tools/pack.py SRC OUT [--ref REF]

SRC is a clone of https://github.com/aruljohn/Bible-kjv (public-domain KJV, one
JSON file per book). OUT is the data file. REF, if given, gets the plain text
stream, for tests.

The text stream is every verse as "N TEXT\\n" (N is the verse number), in
capitals, chapter after chapter. It is cut into 4096-byte blocks, each a raw
deflate stream of its own, so the radio can open any block alone.

File layout, all numbers little-endian:
  0   "KJVB"
  4   u8  version (1)
  5   u8  number of books
  6   u16 number of chapters
  8   u16 number of blocks
  10  u16 block size (4096)
  12  u32 length of the text stream
  16  u32 length of this file
  20  books:    per book  char name[16] (NUL padded), u16 first chapter index, u8 chapters, u8 0
      chapters: (chapters + 1) x u32  offset of each chapter in the text stream
      blocks:   (blocks + 1)   x u32  offset of each block in this file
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
BOOKS = ["Psalms", "Proverbs"] + NEW_TESTAMENT


def main():
    args = sys.argv[1:]
    ref = None
    if "--ref" in args:
        i = args.index("--ref")
        ref = args[i + 1]
        del args[i:i + 2]
    if len(args) != 2:
        sys.exit(__doc__)
    src, out = args

    text = bytearray()
    books = b""
    chapters = []
    for name in BOOKS:
        with open(os.path.join(src, name.replace(" ", "") + ".json"), encoding="utf-8") as f:
            book = json.load(f)
        upper = name.upper().encode("ascii")
        assert len(upper) < 16, name
        books += struct.pack("<16sHBB", upper, len(chapters), len(book["chapters"]), 0)
        for chapter in book["chapters"]:
            chapters.append(len(text))
            for verse in chapter["verses"]:
                words = verse["text"].replace("\u2019", "'").upper().split()  # the source's only non-ASCII sign
                line = "%s %s\n" % (verse["verse"], " ".join(words))
                text += line.encode("ascii")  # stops at any other sign the radio's font may lack
    chapters.append(len(text))

    blocks = []
    for i in range(0, len(text), BLOCK):
        c = zlib.compressobj(9, zlib.DEFLATED, -12)  # raw deflate, 4 KB window
        blocks.append(c.compress(bytes(text[i:i + BLOCK])) + c.flush())

    head_len = 20 + len(books) + 4 * len(chapters) + 4 * (len(blocks) + 1)
    offsets = [head_len]
    for b in blocks:
        offsets.append(offsets[-1] + len(b))
    data = struct.pack("<4sBBHHHII", b"KJVB", 1, len(BOOKS), len(chapters) - 1, len(blocks), BLOCK,
                       len(text), offsets[-1])
    data += books
    data += struct.pack("<%dI" % len(chapters), *chapters)
    data += struct.pack("<%dI" % len(offsets), *offsets)
    data += b"".join(blocks)
    assert len(data) == offsets[-1]

    with open(out, "wb") as f:
        f.write(data)
    if ref:
        with open(ref, "wb") as f:
            f.write(text)
    print("books %d, chapters %d, text %d bytes, blocks %d, file %d bytes (%.0f KB, %d sectors of 4 KB)"
          % (len(BOOKS), len(chapters) - 1, len(text), len(blocks), len(data), len(data) / 1024,
             -(-len(data) // 4096)))


if __name__ == "__main__":
    main()
