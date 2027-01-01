#!/bin/sh
# Makes the book apps (books/) and tests the reader on a PC against every one of those books.
# Usage: tests/run.sh PATH_TO_Bible-kjv   (a clone of https://github.com/aruljohn/Bible-kjv)
set -e
cd "$(dirname "$0")/.."
python3 tools/mkbooks.py "$1"
gcc -std=c11 -Wall -Wextra -Werror -O1 -fsanitize=address,undefined -o build/test_pc tests/test_pc.c src/bible.c src/inflate.c
for d in books/*/; do
	b=$(basename "$d")
	printf '%s: ' "$b"
	build/test_pc "build/$b.bin" "build/$b.txt" | tail -1
done
