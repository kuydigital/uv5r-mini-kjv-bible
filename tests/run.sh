#!/bin/sh
# Makes the apps (books/) and tests the reader on a PC against every one of their texts.
# Usage: tests/run.sh PATH_TO_Bible-kjv [PATH_TO_FM-21-76]
#   a clone of https://github.com/aruljohn/Bible-kjv, and the survival manual's text files (tools/mksurvival.py);
#   without the second, the SURVIVAL app is left as it is and not tested
set -e
cd "$(dirname "$0")/.."
python3 tools/mkbooks.py "$1"
[ -z "$2" ] || python3 tools/mksurvival.py "$2"
gcc -std=c11 -Wall -Wextra -Werror -O1 -fsanitize=address,undefined -o build/test_pc tests/test_pc.c src/bible.c src/inflate.c
for d in books/*/; do
	b=$(basename "$d")
	[ "$b" != survival ] || [ -n "$2" ] || continue
	printf '%s: ' "$b"
	build/test_pc "build/$b.bin" "build/$b.txt" | tail -1
done
