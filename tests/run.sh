#!/bin/sh
# Packs the text, writes it into the app (kjv-bible/text.c) and tests the reader on a PC.
# Usage: tests/run.sh PATH_TO_Bible-kjv   (a clone of https://github.com/aruljohn/Bible-kjv)
set -e
cd "$(dirname "$0")/.."
mkdir -p build
python3 tools/pack.py "$1" build/kjv.bin --ref build/kjv.txt
python3 tools/embed.py build/kjv.bin
gcc -std=c11 -Wall -Wextra -Werror -O1 -fsanitize=address,undefined -o build/test_pc tests/test_pc.c kjv-bible/bible.c kjv-bible/inflate.c
build/test_pc build/kjv.bin build/kjv.txt
