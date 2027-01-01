#!/usr/bin/env python3
"""Make one app per book of the KJV, for every book that fits in one app.

Usage: python3 tools/mkbooks.py SRC [--list]

SRC is a clone of https://github.com/aruljohn/Bible-kjv. For each book, tools/pack.py packs the text and this
joins it with the reader (src/) into one C file, books/<book>/<book>.c, beside a manifest.json. It is one file
because the Apps page looks at no more than 60 C files of a repository (upstream web/lib/repos.js, MAX_FILES).
A book is left out when its file would pass 200,000 characters or its packed text TEXT_MAX bytes (the app's
image may be 48 KB; tools/build.mjs shows the real sizes). --list only prints what fits and what does not.
Do not edit the files under books/ by hand: change src/ and run this again (tests/run.sh does).
"""
import json
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
TEXT_MAX = 42552        # 49,152 less the reader's code (about 5,500 bytes) and some room
SOURCE_MAX = 200000
PREFIX = "KJV "         # every app's name starts with it; a name has 12 characters at most, so 8 are the book's
SHORT = {"ECCLESIASTES": "ECCLES", "SONG OF SOLOMON": "SONG", "LAMENTATIONS": "LAMENT", "ZEPHANIAH": "ZEPHAN",
         "ZECHARIAH": "ZECHAR", "1 CORINTHIANS": "1 COR", "2 CORINTHIANS": "2 COR", "GALATIANS": "GALAT",
         "EPHESIANS": "EPHES", "PHILIPPIANS": "PHILIPP", "COLOSSIANS": "COLOSS", "1 THESSALONIANS": "1 THESS",
         "2 THESSALONIANS": "2 THESS", "1 TIMOTHY": "1 TIM", "2 TIMOTHY": "2 TIM", "REVELATION": "REVEL"}


def read(name):
    return open(os.path.join(ROOT, "src", name)).read()


LOCAL = re.compile(r'^#include "(bible|inflate)\.h"\n', re.M)


def version():
    return re.search(r'#define APP_VERSION "([^"]+)"', read("reader.c.in")).group(1)


def source(what, data, name, title="KJV BIBLE", extra="", verse="VERSE", chapter="CHAPTER"):
    """One app's C file: the reader's code, the packed text `data` and the reader, as the app `name`."""
    code = "\n".join(LOCAL.sub("", read(n)) for n in ("inflate.h", "bible.h", "inflate.c", "bible.c"))
    reader = LOCAL.sub("", read("reader.c.in"))
    for a, b in (("@NAME@", name), ("@TITLE@", title), ("@EXTRA@", extra), ("@VERSE@", verse), ("@CHAPTER@", chapter)):
        reader = reader.replace(a, b)
    rows = ",\n".join(",".join(str(b) for b in data[j:j + 64]) for j in range(0, len(data), 64))
    return ("// %s, for Open UV-5R Mini. Made by tools/%s from src/ and the packed\n"
            "// text: do not edit.\n%s\n"
            "const unsigned char kText[%d] = {\n%s\n};\nconst unsigned kTextLen = %d;\n\n%s"
            % (what, "mksurvival.py" if extra else "mkbooks.py", code, len(data), rows, len(data), reader))


def main():
    args = sys.argv[1:]
    only_list = "--list" in args
    args = [a for a in args if a != "--list"]
    if len(args) != 1:
        sys.exit(__doc__)
    src = args[0]
    out = os.path.join(ROOT, "books")
    tmp = os.path.join(ROOT, "build")
    os.makedirs(tmp, exist_ok=True)
    if not only_list:
        for d in os.listdir(out) if os.path.isdir(out) else []:   # all but a manual's folder (tools/mksurvival.py)
            if d != "survival":
                shutil.rmtree(os.path.join(out, d))
    made, left = [], []
    for book in json.load(open(os.path.join(src, "Books.json"))):
        slug = book.lower().replace(" ", "-")
        data_file = os.path.join(tmp, slug + ".bin")
        subprocess.run([sys.executable, os.path.join(HERE, "pack.py"), src, data_file, "--ref",
                        os.path.join(tmp, slug + ".txt"), "--books", book], check=True, stdout=subprocess.DEVNULL)
        data = open(data_file, "rb").read()
        name = PREFIX + SHORT.get(book.upper(), book.upper())
        chapters = data[6] | data[7] << 8
        text = source("%s, King James Version" % book, data, name)
        if len(data) > TEXT_MAX or len(text) > SOURCE_MAX:
            left.append((book, len(data)))
            continue
        assert len(name) <= 12, name
        made.append((book, name, len(data)))
        if only_list:
            continue
        folder = os.path.join(out, slug)
        os.makedirs(folder)
        open(os.path.join(folder, slug + ".c"), "w").write(text)
        man = {"name": name, "title": "%s (KJV)" % book, "version": version(), "author": "@kuydigital",
               "category": "Books",
               "description": "%s in the King James Version, %d chapter%s. Chapters and verses open like a tree; "
                              "a verse opens the text. UP/DOWN turn the page, 2 and 8 go a verse back or on, "
                              "4 and 6 a chapter. The text is inside the app."
                              % (book, chapters, "" if chapters == 1 else "s"),
               "system": "1.0.18"}
        open(os.path.join(folder, "manifest.json"), "w").write(json.dumps(man, indent=2) + "\n")
    print("%d books fit in one app each: %s" % (len(made), ", ".join(m[0] for m in made)))
    print("%d do not: %s" % (len(left), ", ".join("%s (%d KB)" % (b, n // 1024) for b, n in left)))
    assert len(set(m[1] for m in made)) == len(made)


if __name__ == "__main__":
    main()
