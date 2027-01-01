# KJV Bible apps for Open UV-5R Mini

King James Bible books, each a reader app of its own, that run as user apps on the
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

- 2027-01-01 (afternoon), after Proverbs worked on his radio: make every book
  that does not need splitting an app of its own, so people install the books
  they want. That is 47 of the 66 books, and what `main` is now.

- 2027-01-01 (night): one more app, SURVIVAL: a survival manual in ONE app
  (he does not want it split), with a picture of the cover when it opens.
  Claude chose the US Army's FM 21-76 and which chapters go in; Oliver has not
  yet said whether he agrees with the choice of chapters.

A book's text is inside its app, so there are no packs and no reading of the
shelf. The 19 books too big for one 48 KB app (Genesis, Exodus, Leviticus,
Numbers, Deuteronomy, 1 and 2 Samuel, 1 and 2 Kings, 1 and 2 Chronicles, Job,
Psalms, Isaiah, Jeremiah, Ezekiel, Matthew, Luke, Acts) are not made. Oliver
has not asked for them; they would need parts, the packs on `new-testament`,
or a real data area if the maintainer adds one (issue 250, where Oliver's
comment of 2027-01-01 asks whether a set of book apps is a fair use).

## How it is built

- `src/` is the reader, once: `reader.c.in` (the four app functions, the tree,
  the reading view; `@NAME@` is the app's name), `bible.c` and `inflate.c`
  (plain C, no radio calls, tested on a PC). Change the reader here only.
- `tools/pack.py` packs books from a clone of
  https://github.com/aruljohn/Bible-kjv (the source text is not kept in this
  repo): capitals, one verse per line with its number, raw-deflate blocks of
  4,096 bytes, an index of chapters and of every verse. The format is at the
  top of that file.
- `tools/mkbooks.py` makes `books/<book>/<book>.c` and its `manifest.json` for
  every book that fits: the reader, the two C files and the packed text joined
  into ONE file. One file per app because the Apps page looks at no more than
  60 C files of a repository (upstream `web/lib/repos.js`, `MAX_FILES`); the
  repo has 51 (47 books, the manual, 2 in `src/`, 1 test). Do not edit `books/` by hand,
  and do not add C files carelessly. `tests/run.sh` runs it.
- `tools/mksurvival.py` makes `books/survival/` the same way from the text of
  FM 21-76 (US government work, "approved for public release; distribution is
  unlimited"; the text files come from `sdcard/library/fm21-76` of
  https://github.com/everyday3d/esp32-cyd-survival-wiki and are not kept here).
  The manual is about 500,000 characters and an app holds about 90,000, so it
  has seven chapters: introduction, survival kits, shelters, water, firecraft,
  tropical, signaling (`CHAPTERS` in that file). To the reader a chapter of
  the manual is a book, a section a chapter, a paragraph a verse. The lines it
  adds to the reader (`MANUAL`: section titles in the list, the words SECTION
  and PARAGRAPH, the cover) go where `reader.c.in` has its EXTRA mark; the
  Bible apps are built without them. The cover is drawn by the app, not a
  stored photo: the title as on the manual's title page and a compass rose.
  The manual's figures are not in the app. Image 47.1 KB, 14 sectors.
- App names are "KJV " plus the book in capitals (Oliver's choice, 2027-01-01:
  the radio's Apps menu has no folders, and a name has at most 12 characters,
  so "BIBLE - JAMES" does not fit). Books over 8 letters are shortened: ECCLES,
  SONG, LAMENT, ZEPHAN, ZECHAR, 1 COR, 2 COR, GALAT, EPHES, PHILIPP, COLOSS,
  1 THESS, 2 THESS, 1 TIM, 2 TIM, REVEL (`SHORT` in `mkbooks.py`). The title in
  the list is "KJV BIBLE" in every app; the book's full name is its first row.
- Sizes with the firmware's compiler: images from 6.4 KB (2 John) to 47.9 KB
  (John) of 49,152 bytes; sources up to 177,664 of 200,000 characters (John).
  Apps over 16 KB need the big run slot (system 1.0.18 or newer). All 47
  together would take 318 sectors, more than the shelf's 255: nobody can
  install all of them at once. Working memory `BIBLE_WORK` (5,632 bytes) comes
  from the scratch buffer.
- Navigation as Oliver asked: a tree of chapters and verses (`+`/`-`), the
  book and open chapter pinned at the top; MENU opens or closes, or opens the
  text at a verse; digits jump to a verse of the open chapter, else to a
  chapter; EXIT goes up a level and, on a chapter, leaves the app. Reading:
  UP/DOWN page, 2/8 verse, 4/6 chapter, EXIT back to the tree. The place last
  read is kept (storage feature, one record per app) and the tree opens on it.
- The title bar shows 14 characters in all (title plus the text at its right),
  so a long name is cut while reading ("SONG OF SO 1 V2").

## What has been tested, and what has not

- PC: `tests/run.sh` checks every chapter, verse and screen line of all 47
  books and of the manual against the text they were packed from (2027-01-01:
  all passed). For the manual that is the text after `mksurvival.py` has cut
  it into sections and paragraphs; nobody has read that cut against the
  manual, and this copy of the text has small faults ("30centimeter").
- Firmware's own compiler (upstream `461e69d`): all 48 apps build.
- Emulator, SURVIVAL 0.5: cover, list, a chapter's sections with their titles,
  reading, page, next section, back, leaving, opening again on the kept place.
  Screens: `docs/survival-screens.png`. Never on a radio.
- Emulator (same firmware): version 0.3, three apps (Jude with one chapter,
  John the biggest, Song of Solomon) through the list, reading, page, next
  chapter and back, screens in `docs/emulator-screens.png`; version 0.4, KJV
  JAMES and KJV 1 COR opened, read and moved a chapter on. The others were not
  run in the emulator.
- Radio (2027-01-01): Oliver installed version 0.2 (one app named KJV BIBLE
  holding Proverbs) and reported "installed without issues and works
  perfectly", then JAMES of version 0.3 "with no problems". He did not say how
  fast pages turn, and no timing was measured. No app of version 0.4 (the
  KJV names) or 0.5 (same reader, made with the manual's hooks) has been
  reported from a radio yet.
- Apps page (2027-01-01, in Chrome on Oliver's Mac, no radio connected): it
  listed all 47 of version 0.3 under "kuydigital's". Version 0.4 not looked at.
- The New Testament version (branch `new-testament`) has only run in the
  emulator, never on a radio. The browser IDE is not tested.

## Building and testing

- PC tests: `sh tests/run.sh PATH_TO_Bible-kjv [PATH_TO_FM-21-76-TEXT]` (gcc
  with sanitizers). It also makes `books/` again from `src/`; without the
  second path the SURVIVAL app is left as it is and not tested.
- The real build needs a clone of the firmware with `build/site/toolchain/`
  holding `llvm.wasm.gz` and `clang-include.json` (from the release
  `build-dependencies` of MegaTheLEGEND/UV-5R-Mini-Apps) and
  `libclang_rt.builtins.a` (from pi32v2-llvm, `sh tools/fetch_toolchain.sh`).
  In that clone: `SHELF="KJV JUDE,KJV JOHN" node <this repo>/tools/build.mjs <this repo>`
  builds every book and writes `build/ext.bin`, an external flash with the
  apps named in SHELF on the shelf.
- Emulator: in the firmware clone, `make TOOLCHAIN=<pi32v2-llvm>/bin`, unpack
  `pi32v2-isa` (same release), then
  `APP="KJV JUDE" PI32V2_ISA=... PI32V2_TOOLS=... node <this repo>/tools/emu.mjs <this repo>/build "open:LAMP" "name:KEY KEY" ...`
  (the first step presses LAMP, which opens the app) and
  `python3 tools/shots.py build/shots out.png` to see the screens.
- Logic that does not touch the radio stays in `bible.c`/`inflate.c`, plain C.
- `APP_VERSION` in `src/reader.c.in` is the version of every book;
  `mkbooks.py` writes it into each manifest. Raise it with every change.
- Nothing counts as working on a radio until Oliver has installed and
  tried it. Say plainly which of the three it was: PC test, emulator, radio.

## Sharing

The firmware's Apps page installs apps from public GitHub repositories only.
Each folder under `books/` has the `manifest.json` that page reads. Oliver made this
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
