#!/usr/bin/env python3
"""Cut the data file into data packs: small apps whose only job is to hold a part of the text.

Usage: python3 tools/mkpacks.py DATAFILE [PARTS]

Writes kjv-nt-1/ ... kjv-nt-N/ at the top of the repo, each with a C file and a manifest.json. An app image is at most
48 KB and its source at most 200,000 characters (upstream web/lib/appfiles.js), which is why the bytes are written as
decimal numbers without spaces.

Each pack's bytes start with a 20-byte head: "KJVPACK1", u8 its number from 0, u8 how many packs, u16 0,
u32 CRC-32 of the data file, u32 bytes of the data file in each pack (the last has fewer). kjv-bible/kjv.c reads it.
"""
import json
import os
import struct
import sys
import zlib

VERSION = "1.0"
SOURCE = '''// KJV NT %(n)d: part %(n)d of %(of)d of the New Testament's text for the KJV BIBLE app.
// Made by tools/mkpacks.py from the data file: do not edit. Raise VERSION there when the text changes.
#include "app/userapp.h"

#define APP_VERSION "%(version)s"

static bool s_redraw;

__attribute__((aligned(16))) static const uint8_t kPack[%(len)d] = {
%(bytes)s
};

static void enter(void) { s_redraw = true; }
static void leave(void) { }

static AppsResult_t key(KEY_Code_t k)
{
	return k == KEY_ACT_EXIT ? APPS_EXIT : APPS_STAY;
}

static AppsResult_t tick(bool full)
{
	volatile unsigned at = 8;       // read where the compiler can't see, so that the bytes stay in the app
	char b[22], *o;

	if (full)
		Clear("KJV NT", "DATA");
	if (full || s_redraw) {
		s_redraw = false;
		o = Put(b, "PART ");
		o = PutInt(o, kPack[at] + 1);
		o = Put(o, " OF ");
		PutInt(o, kPack[at + 1]);
		Print(2, b, COLOR_TEXT);
		Print(4, "TEXT FOR KJV BIBLE.", COLOR_DIM);
		Print(5, "OPEN THAT APP TO", COLOR_DIM);
		Print(6, "READ. KEEP THIS ONE", COLOR_DIM);
		Print(7, "INSTALLED.", COLOR_DIM);
		Print(9, "EXIT   LEAVE", COLOR_DIM);
	}
	return APPS_STAY;
}

USER_APP("KJV NT %(n)d", enter, key, tick, leave, "EXIT   LEAVE");
'''


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    data = open(sys.argv[1], "rb").read()
    parts = int(sys.argv[2]) if len(sys.argv) == 3 else 9
    chunk = -(-len(data) // parts)
    chunk += -chunk % 16
    stamp = zlib.crc32(data)
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    for i in range(parts):
        part = data[i * chunk:(i + 1) * chunk]
        raw = b"KJVPACK1" + struct.pack("<BBHII", i, parts, 0, stamp, chunk) + part
        lines = [",".join(str(b) for b in raw[j:j + 64]) for j in range(0, len(raw), 64)]
        text = SOURCE % {"n": i + 1, "of": parts, "version": VERSION, "len": len(raw), "bytes": ",\n".join(lines)}
        assert len(text) <= 200000, "pack %d: its source is %d characters" % (i + 1, len(text))
        folder = os.path.join(root, "kjv-nt-%d" % (i + 1))
        os.makedirs(folder, exist_ok=True)
        with open(os.path.join(folder, "kjv_nt_%d.c" % (i + 1)), "w") as f:
            f.write(text)
        manifest = {
            "name": "KJV NT %d" % (i + 1),
            "title": "KJV NT data %d of %d" % (i + 1, parts),
            "version": VERSION,
            "author": "@kuydigital",
            "category": "Tools",
            "description": "Part %d of %d of the New Testament's text for the KJV BIBLE app. It does nothing by itself: "
                           "install all %d parts and KJV BIBLE." % (i + 1, parts, parts),
            "source": "kjv_nt_%d.c" % (i + 1),
            "system": "1.0.18",
        }
        with open(os.path.join(folder, "manifest.json"), "w") as f:
            json.dump(manifest, f, indent=2)
            f.write("\n")
    print("%d packs, %d bytes of the data file in each, stamp %08X, longest source %d characters"
          % (parts, chunk, stamp, max(len(open(os.path.join(root, "kjv-nt-%d" % (i + 1), "kjv_nt_%d.c" % (i + 1))).read())
                                      for i in range(parts))))


if __name__ == "__main__":
    main()
