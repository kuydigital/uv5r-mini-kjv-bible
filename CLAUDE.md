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
- 2027-01-01: do not wait for the maintainer's answer to
  https://github.com/MegaTheLEGEND/Open-UV5R-Mini/issues/250 any longer, and
  start with the New Testament only (Psalms and Proverbs dropped for now).
  The route is "data packs": the text is cut into apps that only hold data,
  because the firmware keeps the sectors of installed apps and nothing else.
  If the maintainer adds a real data area later, move to it.

Facts behind this, from the upstream source (`src/driver/extflash.h`,
`src/module/shelf.c`, `src/module/map.h`, `docs/PATCH-UPDATE.md`), read at
commit `6b29d75` (2026-12-31):

- The external flash is a 2 MB chip. Only `0x100000`-`0x200000` (the app
  shelf, 255 sectors of 4 KB) is open for apps, shared by all of them.
- An app on the shelf is: a 256-byte page with its header (`XAP1`, size,
  sectors at byte 14, name at byte 24), its image, then two data sectors.
- An app's image is at most 48 KB (`MAP_BIG_LEN`, from system 1.0.18) and its
  source at most 200,000 characters (`web/lib/appfiles.js`).
- The shelf counts every sector no app claims as free, and since 2026-12-29
  the radio may move apps to make room for a big one. So never remember where
  a pack is between runs: `kjv.c` finds the packs again each time it opens.
- `EXTFLASH_Read` has no fence and is a frozen call. The shelf's header layout
  is not a promised interface: a firmware update can break the pack search.
- The guide says "at most 10 apps of your own are in a radio at a time".
  This project is exactly 10: the reader and 9 packs.

## How it is built

- `tools/pack.py` makes the data file (`build/kjv.bin`, 417 KB) from a clone
  of https://github.com/aruljohn/Bible-kjv (the source text is not kept in
  this repo): 27 books, 260 chapters, 7,957 verses. Text is in capitals, one
  verse per line with its number, in raw-deflate blocks of 4,096 bytes; there
  is an index of chapters and of every verse. The format is at the top of that file.
- `tools/mkpacks.py` cuts the data file into `kjv-nt-1/` ... `kjv-nt-9/`:
  generated apps, each with 47,504 bytes of the file after a 20-byte head.
  Do not edit them by hand. If the text or format changes, regenerate all nine
  and raise `VERSION` in `mkpacks.py`; the reader refuses packs whose stamps differ.
- `kjv-bible/` is the reader app: `kjv.c` (the four app functions, the pack
  search, the tree, the reading view), `bible.c` and `inflate.c` (plain C, no
  radio calls, tested on a PC). Image 6.3 KB. Working memory `BIBLE_WORK`
  (5,632 bytes) comes from the scratch buffer.
- Navigation as Oliver asked: a tree of books, chapters and verses (`+`/`-`),
  the open book and chapter pinned at the top; MENU opens or closes, or opens
  the text at a verse; digits jump to a verse of the open chapter, else to a
  chapter of the open book; EXIT goes up a level. Reading: UP/DOWN page,
  2/8 verse, 4/6 chapter, EXIT back to the tree. The place last read is kept
  (storage feature) and the tree opens on it.
- All ten apps take 130 of the shelf's 255 sectors.

## What has been tested, and what has not

- PC: `tests/run.sh` (every chapter, verse and screen line against the source text).
- Emulator, with the firmware built from upstream `6b29d75`: the ten apps
  built with the firmware's own compiler, put on an emulated shelf, and the
  reader driven through the tree, reading, verse and chapter keys, leaving and
  reopening (the kept place comes back), a missing pack, and a pack opened by
  itself. Screens: `docs/emulator-screens.png`.
- Not on a radio. Nothing here has been installed on real hardware.
- Not measured: how long unpacking one 4 KB block takes on the radio. The
  firmware wants no function to run longer than about 20 ms; if it is too
  slow, unpack over several ticks or use smaller blocks.
- Apps page (2027-01-01, in Chrome): the link above finds the repo and lists
  all ten apps with their descriptions. Adding it and installing on a radio
  are not tested; neither is the browser IDE.

## Building and testing

- PC tests: `sh tests/run.sh PATH_TO_Bible-kjv` (gcc with sanitizers), then
  `python3 tools/mkpacks.py build/kjv.bin` if the packs must be regenerated.
- The real build needs a clone of the firmware with `build/site/toolchain/`
  holding `llvm.wasm.gz` and `clang-include.json` (from the release
  `build-dependencies` of MegaTheLEGEND/UV-5R-Mini-Apps) and
  `libclang_rt.builtins.a` (from pi32v2-llvm, `sh tools/fetch_toolchain.sh`).
  In that clone: `node <this repo>/tools/build.mjs <this repo>` builds the ten
  apps and writes `build/ext.bin`, an external flash with them on the shelf.
- Emulator: in the firmware clone, `make TOOLCHAIN=<pi32v2-llvm>/bin`, unpack
  `pi32v2-isa` (same release), then
  `PI32V2_ISA=... PI32V2_TOOLS=... node <this repo>/tools/emu.mjs <this repo>/build "name:KEY KEY" ...`
  and `python3 tools/shots.py build/shots out.png` to see the screens.
- Logic that does not touch the radio stays in `bible.c`/`inflate.c`, plain C.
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
