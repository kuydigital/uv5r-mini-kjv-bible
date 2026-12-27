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

Oliver decided on 2026-12-27:

- The text lives on the radio's external flash, not inside the app image.
- The selection is the New Testament plus Psalms and Proverbs. The whole
  Bible does not fit (see the measurements below).

Facts behind this, from the upstream source at commit `d0be929`
(`src/driver/extflash.h`, `src/driver/extflash_map.h`, `src/module/shelf.c`,
`docs/PATCH-UPDATE.md`):

- The external flash is a 2 MB chip. Only `0x100000`-`0x200000` (the app
  shelf, 255 sectors of 4 KB, 1,020 KB) is open for apps, shared by all of them.
- An app may call `EXTFLASH_Read` and `EXTFLASH_Program`. Both are frozen
  calls, and the docs warn that `EXTFLASH_Program` can damage what is stored.
- The shelf counts every sector that no app's header claims as free. Raw data
  written there is overwritten by the next app that is installed. Data found
  before the shelf has its mark is "foreign", and the owner is offered to erase it.

Measured on a PC (not on a radio) with a public-domain KJV text, upper-cased:

| Selection | Raw | 4 KB-block deflate | Word-code estimate |
| --- | --- | --- | --- |
| Whole Bible | 4,045 KB | 1,573 KB | 1,265 KB |
| NT + Psalms + Proverbs | 1,225 KB | 508 KB | 410 KB |
| New Testament | 928 KB | 383 KB | 312 KB |

## Open design question: how the text is kept safe and loaded

There is no supported way today for an app to keep a large data file. This is
for Oliver to decide. Do not pick silently. Candidates, none built yet:

- ask the firmware's maintainer for a reserved data area or data-file feature;
- split the text into data packs that are installed as shelf apps, so their
  sectors are claimed, and have the reader app read them with `EXTFLASH_Read`;
- write raw data into unclaimed shelf sectors (can be overwritten, see above).

The compression format is also not chosen yet. The radio gives an app 1,536
bytes of variables and a 16 KB scratch buffer, so it must decompress in that.

Use `/grill-me` to work through this decision.

## Building and testing

- No local toolchain is required. Paste the source into the browser IDE,
  click Build, and run it in the emulator there.
- With a clone of the upstream firmware: `node tests/userapp_host.mjs --emu`
  builds the examples and runs one in the emulator.
- Logic that does not touch the radio (verse lookup, decompression, line
  wrapping, paging) should be plain C that also compiles on a PC with `gcc`,
  so it can be tested there first. Keep it apart from the four app functions.
- Nothing counts as working on a radio until Oliver has installed and
  tried it. Say plainly which of the three it was: PC test, emulator, radio.

## Sharing

The firmware's Apps page installs apps from public GitHub repositories only.
This repo is private. Ask Oliver before making it public.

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
