#!/usr/bin/env python3
"""Write the data file as kjv-bible/text.c, so that the text is inside the reader app.

Usage: python3 tools/embed.py DATAFILE

An app's image is at most 48 KB and its source, all files together, at most 200,000 characters (upstream
web/lib/repos.js), which is why the bytes are decimal numbers without spaces. Do not edit text.c by hand.
"""
import os
import sys


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    data = open(sys.argv[1], "rb").read()
    lines = [",".join(str(b) for b in data[j:j + 64]) for j in range(0, len(data), 64)]
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "kjv-bible", "text.c")
    with open(out, "w") as f:
        f.write("// The text, as tools/pack.py packed it. Made by tools/embed.py: do not edit.\n"
                "const unsigned char kText[%d] = {\n%s\n};\nconst unsigned kTextLen = %d;\n"
                % (len(data), ",\n".join(lines), len(data)))
    print("kjv-bible/text.c: %d bytes of text data, %d characters of source" % (len(data), os.path.getsize(out)))


if __name__ == "__main__":
    main()
