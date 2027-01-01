#!/usr/bin/env python3
"""Make the SURVIVAL app: chosen chapters of the US Army's survival manual FM 21-76 in one app.

Usage: python3 tools/mksurvival.py SRC

SRC is a folder with the manual as plain text files (0001.txt ...), as in sdcard/library/fm21-76 of
https://github.com/everyday3d/esp32-cyd-survival-wiki (the text is not kept in this repo). FM 21-76 is a work of
the US government, "approved for public release; distribution is unlimited".

The whole manual is about 500,000 characters and one app holds about 100,000, so CHAPTERS below names the ones
that go in. To the reader (src/) a chapter of the manual is a book, a section of it a chapter and a paragraph a
verse; tools/pack.py packs them as it does the Bible. A section's title is its heading in the manual, cut to 15
characters; the text before a chapter's first heading is the section OVERVIEW. A CAUTION, WARNING or NOTE is
joined to the paragraph it is about. The manual's figures are not in the app, though the text names them.
The cover is drawn by the app: the title as on the manual's title page, and a compass rose made below.
"""
import glob
import json
import math
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
sys.path.insert(0, HERE)
import mkbooks  # noqa: E402

NAME = "SURVIVAL"
# (chapter of the manual, its name in the app: 15 characters at most)
CHAPTERS = [(1, "INTRODUCTION"), (3, "SURVIVAL KITS"), (5, "SHELTERS"), (6, "WATER"), (7, "FIRECRAFT"),
            (14, "TROPICAL"), (19, "SIGNALING")]
SMALL = {"a", "an", "the", "of", "and", "in", "to", "for", "on", "or", "with", "from", "by", "as", "at"}
CALLOUTS = ("CAUTION", "WARNING", "NOTE", "DANGER")
SIGNS = {"\u2019": "'", "\u2018": "'", "\u201c": '"', "\u201d": '"', "\u2013": "-", "\u2014": "-", "\u00b0": " DEG ",
         "\u00bd": "1/2", "\u00bc": "1/4", "\u00be": "3/4", "\u2022": "-", "\u00d7": "X", "`": "'", "~": "-",
         "{": "(", "}": ")", "|": "/", "\u00e9": "E", "\u00f1": "N"}
OLIVE, CREAM = 0x4A84, 0xF79A   # RGB565
ROSE = 35                       # the compass rose is ROSE x ROSE pixels


def clean(s):
    for a, b in SIGNS.items():
        s = s.replace(a, b)
    s = re.sub(r"(\w)' (t|s|re|ll|ve|d|m)\b", r"\1'\2", s)   # "can' t" in this copy of the text
    s = " ".join(s.upper().split())
    bad = sorted(set(c for c in s if not " " <= c <= "_"))      # the radio's font has these 64 signs only
    assert not bad, (bad, s[:80])
    return s


def chapters(src):
    text = "".join(open(f, encoding="utf-8", errors="replace").read() + "\n"
                   for f in sorted(glob.glob(os.path.join(src, "*.txt"))))
    text = re.sub(r"FM 21-76 US ARMY SURVIVAL MANUAL Reprinted as[^\n]*?Page \d+ of 233", "", text)
    heads = [(m.start(), int(m.group(1))) for m in re.finditer(r"\n\s*CHAPTER (\d+) - [A-Z ,'-]+\s*\n", text)]
    heads = heads[-23:]                                         # the ones before them are the table of contents
    assert [n for _, n in heads] == list(range(1, 24)), heads
    ends = [p for p, _ in heads[1:]] + [len(text)]
    return {n: text[p:e] for (p, n), e in zip(heads, ends)}


def heading(raw):
    """Is this line of the manual a heading: all in capitals, or a short line with a capital on every word?"""
    line = " ".join(raw.split())
    words = line.split()
    if not 3 < len(line) < 40 or not re.fullmatch(r"[A-Za-z][A-Za-z ,'/()-]+", line) or line.rstrip(":") in CALLOUTS:
        return False
    if line == line.upper():
        return True
    return (len(words) > 1 or len(line) > 5) and not re.fullmatch(r"[A-Z] -.*", line) and line[-1] != "-" \
        and all(w[0].isupper() or w.lower() in SMALL for w in words) and words[0][0].isupper()


def sections(body):
    """[(title, [paragraph])] of one chapter."""
    out, callout = [["OVERVIEW", []]], ""
    for raw in body.split("\n")[2:]:                            # after the chapter's own heading
        line = clean(raw)
        if not line:
            continue
        if line.rstrip(":") in CALLOUTS:
            callout = line.rstrip(":") + ": "
        elif heading(raw) and not callout:
            out.append([line, []])
        else:
            out[-1][1].append(callout + line)
            callout = ""
    return [(t, p) for t, p in out if p]


def short(title):
    """A title in the 15 characters a row has for it: whole words, and the start of the word that is cut."""
    cut = title[:15]
    if len(title) > 15 and title[15] != " " and " " in cut and len(cut) - cut.rindex(" ") < 4:
        cut = cut[:cut.rindex(" ")]
    return cut.strip()


def rose():
    """The compass rose, one bit a pixel, rows of ROSE bits, the top left first."""
    bits, c = [], (ROSE - 1) / 2
    for y in range(ROSE):
        for x in range(ROSE):
            dx, dy = x - c, y - c
            d = math.hypot(dx, dy)
            u, v = (dx + dy) / math.sqrt(2), (dx - dy) / math.sqrt(2)
            on = (c - 2.2 <= d <= c - 0.8                                   # the ring
                  or abs(dx) <= (c - 3 - abs(dy)) / 4.5 or abs(dy) <= (c - 3 - abs(dx)) / 4.5   # N, E, S, W
                  or abs(u) <= (c * 0.55 - abs(v)) / 3.5 or abs(v) <= (c * 0.55 - abs(u)) / 3.5)
            bits.append(on and d <= c)
    data = bytearray((len(bits) + 7) // 8)
    for i, b in enumerate(bits):
        if b:
            data[i // 8] |= 0x80 >> (i % 8)
    return bytes(data)


def extra(titles, first):
    r = rose()
    return """#define MANUAL 1
#define UNIT_CHAPTERS " S"          // sections
#define UNIT_VERSES   " P"          // paragraphs
#define UNIT_VERSE    "P"

static const uint8_t kFirst[%d] = { %s };   // a book's first section in kTitles
static const char    kTitles[%d][16] = {
%s
};
static const uint8_t kRose[%d] = { %s };

#define C_PAPER 0x%04Xu             // olive drab
#define C_INK   0x%04Xu             // cream

static void draw_cover(void)
{
	unsigned i;

	ST7735S_FillRect(0, 0, 128, 128, C_PAPER);
	UI_PrintString("FM 21-76", 4, 3, C_INK, C_PAPER, 1);
	ST7735S_FillRect(4, 13, 120, 2, C_INK);
	UI_PrintString("US ARMY", 22, 19, C_INK, C_PAPER, 2);
	UI_PrintString("SURVIVAL", 16, 37, C_INK, C_PAPER, 2);
	UI_PrintString("MANUAL", 28, 55, C_INK, C_PAPER, 2);
	ST7735S_FillRect(4, 74, 120, 2, C_INK);
	ST7735S_SetWindow(8, 84, %d, %d);
	for (i = 0; i < %du * %du; i++)
		ST7735S_PushPixel(kRose[i >> 3] & (0x80u >> (i & 7u)) ? C_INK : C_PAPER);
	ST7735S_End();
	UI_PrintString("SELECTED", 54, 86, C_INK, C_PAPER, 1);
	UI_PrintString("CHAPTERS", 54, 97, C_INK, C_PAPER, 1);
	UI_PrintString("PRESS A KEY", 54, 112, C_INK, C_PAPER, 1);
}
""" % (len(first), ", ".join(map(str, first)), len(titles),
       "\n".join('\t"%s",' % t for t in titles), len(r), ",".join(map(str, r)), OLIVE, CREAM,
       ROSE, ROSE, ROSE, ROSE)


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    all_chapters = chapters(sys.argv[1])
    tmp = os.path.join(ROOT, "build", "survival-src")
    os.makedirs(tmp, exist_ok=True)
    titles, first, names = [], [], []
    for n, name in CHAPTERS:
        secs = sections(all_chapters[n])
        assert len(name) <= 15 and len(secs) < 100, name
        first.append(len(titles))
        titles += [short(t) for t, _ in secs]
        names.append(name)
        book = {"book": name, "chapters": [
            {"chapter": str(i), "verses": [{"verse": str(j), "text": p} for j, p in enumerate(paras, 1)]}
            for i, (_, paras) in enumerate(secs, 1)]}
        json.dump(book, open(os.path.join(tmp, name.replace(" ", "") + ".json"), "w"))
        print("%-13s %2d sections, %3d paragraphs" % (name, len(secs), sum(len(p) for _, p in secs)))
    data_file = os.path.join(ROOT, "build", "survival.bin")
    subprocess.run([sys.executable, os.path.join(HERE, "pack.py"), tmp, data_file, "--ref",
                    os.path.join(ROOT, "build", "survival.txt"), "--books", ",".join(names)], check=True)
    data = open(data_file, "rb").read()
    text = mkbooks.source("The US Army's survival manual FM 21-76, chosen chapters", data, NAME, title="SURVIVAL",
                          extra=extra(titles, first), verse="PARAGRAPH", chapter="SECTION")
    assert len(text) <= mkbooks.SOURCE_MAX, len(text)
    folder = os.path.join(ROOT, "books", "survival")
    os.makedirs(folder, exist_ok=True)
    open(os.path.join(folder, "survival.c"), "w").write(text)
    man = {"name": NAME, "title": "US Army Survival Manual (chosen chapters)", "version": mkbooks.version(),
           "author": "@kuydigital", "category": "Books",
           "description": "Seven chapters of the US Army's survival manual FM 21-76: introduction, survival kits, "
                          "shelters, water, firecraft, tropical survival and signaling. "
                          "Chapters, sections and paragraphs open like a tree; UP/DOWN turn the page. Text only: "
                          "the manual's figures are not in the app. The text is inside the app.",
           "system": "1.0.18"}
    open(os.path.join(folder, "manifest.json"), "w").write(json.dumps(man, indent=2) + "\n")
    print("source %d characters, text %d bytes packed" % (len(text), len(data)))


if __name__ == "__main__":
    main()
