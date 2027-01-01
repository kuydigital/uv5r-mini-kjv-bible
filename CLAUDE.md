# KJV Bible app for Open UV-5R Mini

A King James Bible reader that runs as a user app on the
[Open UV-5R Mini](https://megathelegend.github.io/Open-UV5R-Mini/) firmware
(Baofeng UV-5R Mini handheld). Owner: Oliver Kuy (@kuydigital).

General coding behaviour for this repo: @docs/karpathy-guidelines.md

## Read these before writing app code

The firmware changes often. The facts below were taken from upstream commit
`d0be929` (December 2026). When one of them matters to a decision, check it
against the current upstream file first.

- App guide: https://github.com/MegaTheLEGEND/Open-UV5R-Mini/blob/main/docs/MAKE-APPS.md
- Everything an app may call: https://github.com/MegaTheLEGEND/Open-UV5R-Mini/blob/main/docs/app_api.h
- Example apps: https://github.com/MegaTheLEGEND/Open-UV5R-Mini/tree/main/web/examples
- Browser IDE (build, emulator, install): https://megathelegend.github.io/Open-UV5R-Mini/remote.html#make

## The platform, in short

- MCU is a JieLi AC695N (pi32v2 core, not ARM). Screen is 128 x 128 pixels, colour.
- Apps are C. A `.cpp` file (C++17) also builds, without `new`/`delete`, `std::`,
  exceptions or RTTI.
- An app is four functions plus one `USER_APP` line:
  `enter` (opens), `key` (one key press), `tick` (about every 10 ms, draw here),
  `leave` (closes). Start from `web/examples/hello.c` upstream.
- Only functions listed in upstream `src/module/modules.def` can be called.
  Anything else fails the build with "apps can't use this one".
- There is no `printf`. Build text with `Put` and `PutInt`.

## Hard limits

- Code: 16 KB, or 48 KB on a newer system that runs apps from external flash.
- Variables: 1,536 bytes, shared by all apps, zeroed each time the app opens.
  Big tables must be `static const` so they stay in flash.
- Saved data (storage feature): one record per app, 256 bytes guaranteed,
  up to 4,076 bytes on revision 2. At most one save every 5 seconds.
- Scratch buffer: 16 KB from `SCRATCH_Get`, not kept between runs.
- Never block: no loop longer than about 20 ms. Remember a time in
  `gAppsUptimeMs` instead of waiting. The radio restarts itself if a function
  does not return for a few seconds.
- Draw only what changed (use a redraw flag). Redrawing every tick flickers.
- EXIT must close the app (`return APPS_EXIT`).
- App name: capitals, at most 12 characters.
- Text: `Print(row, text, color)` gives 10 rows of 21 characters under the
  title bar. Small letters are drawn as capitals.
- Up to 24 source files in one folder. A multi-file app needs a
  `manifest.json` whose `sources` list has the `USER_APP` file first.
- Raise `APP_VERSION` with every change, or the Apps page offers no update.

## Decided: what text, and where it lives

Oliver's decisions:

- 2026-12-27: the text lives on the radio's external flash, not inside the app.
- 2027-01-01 (morning): stop waiting for the maintainer's answer to
  https://github.com/MegaTheLEGEND/Open-UV5R-Mini/issues/250 and build the New
  Testament with "data packs" (nine apps that only hold text, plus the reader).
  That works in the emulator and is kept on the branch `new-testament`.
- 2027-01-01 (midday): for now only the book of Proverbs, so that installing
  is short and fast; his radio has other apps and may not have room for the
  New Testament. This is what `main` is.

Proverbs is small enough (37 KB packed) to be inside the reader app itself,
so `main` is one app with no packs and no reading of the shelf. If the text
grows past what one 48 KB app holds, go back to the packs on `new-testament`,
or to a real data area if the maintainer adds one.

## How it is built

- `tools/pack.py` makes the data file (`build/kjv.bin`) from a clone of
  https://github.com/aruljohn/Bible-kjv (the source text is not kept in this
  repo). `--books` names the books; the default is Proverbs: 31 chapters,
  915 verses, 37,832 bytes. Text is in capitals, one verse per line with its
  number, in raw-deflate blocks of 4,096 bytes, with an index of chapters and
  of every verse. The format is at the top of that file.
- `tools/embed.py` writes the data file as `kjv-bible/text.c`. Do not edit
  that file by hand. `tests/run.sh` runs both tools, so it is always current.
- `kjv-bible/` is the app: `kjv.c` (the four app functions, the tree, the
  reading view), `bible.c` and `inflate.c` (plain C, no radio calls, tested on
  a PC), `text.c` (the text). Image 43.3 KB of the 48 KB an app may have, so
  it runs from the big run slot (system 1.0.18 or newer); 13 shelf sectors.
  All its sources together are about 160,000 characters of the 200,000 allowed.
  Working memory `BIBLE_WORK` (5,632 bytes) comes from the scratch buffer.
- Navigation as Oliver asked: a tree of books, chapters and verses (`+`/`-`),
  the open book and chapter pinned at the top; MENU opens or closes, or opens
  the text at a verse; digits jump to a verse of the open chapter, else to a
  chapter; EXIT goes up a level. With one book it is open from the start and
  EXIT on a chapter leaves the app. Reading: UP/DOWN page, 2/8 verse,
  4/6 chapter, EXIT back to the tree. The place last read is kept (storage
  feature) and the tree opens on it.
- The title bar shows 14 characters in all (title plus the text at its right).

## What has been tested, and what has not

- PC: `tests/run.sh` (every chapter, verse and screen line against the source text).
- Emulator, with the firmware built from upstream `461e69d` (2026-12-31): the
  app built with the firmware's own compiler, opened, and driven through the
  tree, reading, verse and chapter keys, the last verse, leaving and reopening
  (the kept place comes back). Screens: `docs/emulator-screens.png`.
- Radio (2027-01-01): Oliver installed version 0.2 (Proverbs) from the Apps
  page on his radio, which runs the latest Open UV-5R Mini, and reported
  "installed without issues and works perfectly". He did not say how fast
  pages turn, and no timing was measured.
- The New Testament version (branch `new-testament`) has only run in the
  emulator, never on a radio. The browser IDE is not tested.
- Measured on a PC, packed sizes of all 66 books: 47 fit in one app each
  (about 42 KB of text beside the reader's code); 19 need two or three parts
  (Psalms, Isaiah and Jeremiah three), 88 apps in all; 1.7 MB together.

## Building and testing

- PC tests: `sh tests/run.sh PATH_TO_Bible-kjv` (gcc with sanitizers). It also
  repacks the text and rewrites `kjv-bible/text.c`.
- The real build needs a clone of the firmware with `build/site/toolchain/`
  holding `llvm.wasm.gz` and `clang-include.json` (from the release
  `build-dependencies` of MegaTheLEGEND/UV-5R-Mini-Apps) and
  `libclang_rt.builtins.a` (from pi32v2-llvm, `sh tools/fetch_toolchain.sh`).
  In that clone: `node <this repo>/tools/build.mjs <this repo>` builds every
  app folder here and writes `build/ext.bin`, an external flash with them on the shelf.
- Emulator: in the firmware clone, `make TOOLCHAIN=<pi32v2-llvm>/bin`, unpack
  `pi32v2-isa` (same release), then
  `PI32V2_ISA=... PI32V2_TOOLS=... node <this repo>/tools/emu.mjs <this repo>/build "name:KEY KEY" ...`
  and `python3 tools/shots.py build/shots out.png` to see the screens.
- Logic that does not touch the radio stays in `bible.c`/`inflate.c`, plain C.
- Raise `APP_VERSION` in `kjv.c` and `version` in `manifest.json` together.
- Nothing counts as working on a radio until Oliver has installed and
  tried it. Say plainly which of the three it was: PC test, emulator, radio.

## Sharing

The firmware's Apps page installs apps from public GitHub repositories only.
Each app folder here has the `manifest.json` that page reads. Oliver made this
repo public on 2027-01-01 for that. Everything pushed here is public: no
secrets, and nothing of his that is not meant to be seen. The link that offers
the repo on the Apps page:
https://megathelegend.github.io/Open-UV5R-Mini/remote.html?add=kuydigital/uv5r-mini-kjv-bible

## Skills in this repo

`.claude/skills/` holds five skills copied from
[mattpocock/skills](https://github.com/mattpocock/skills) (MIT, commit `688f28b`):
`tdd`, `diagnosing-bugs`, `prototype`, `grill-me` and `grilling` (which
`grill-me` calls). Their examples are web and TypeScript flavoured; apply the
method, not the examples. `tdd` mentions the `codebase-design` and
`code-review` skills, which are not installed here: skip those references.
The `prototype` skill's UI branch assumes a web app; for this project a
prototype is a throwaway `.c` app in the emulator or a small PC program.

`docs/karpathy-guidelines.md` is the CLAUDE.md from
[forrestchang/andrej-karpathy-skills](https://github.com/forrestchang/andrej-karpathy-skills)
(MIT per its README, commit `2c60614`), unchanged.
