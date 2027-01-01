# KJV Bible for Open UV-5R Mini

Books of the King James Version as apps for the
[Open UV-5R Mini](https://megathelegend.github.io/Open-UV5R-Mini/) firmware,
by Oliver Kuy. Each book is an app of its own, so you install the ones you
want.

Status: Proverbs (version 0.2) and James (version 0.3) were installed and
work on a radio. The apps of version 0.5 pass their PC tests and build; none
of them has been on a radio yet.

![Screens from the emulator](docs/emulator-screens.png)

## The books

`books/` has 47 apps, every book that fits in one app of 48 KB:

Joshua, Judges, Ruth, Ezra, Nehemiah, Esther, Proverbs, Ecclesiastes, Song of
Solomon, Lamentations, Daniel, Hosea, Joel, Amos, Obadiah, Jonah, Micah,
Nahum, Habakkuk, Zephaniah, Haggai, Zechariah, Malachi, Mark, John, Romans,
1 and 2 Corinthians, Galatians, Ephesians, Philippians, Colossians, 1 and 2
Thessalonians, 1 and 2 Timothy, Titus, Philemon, Hebrews, James, 1 and 2
Peter, 1, 2 and 3 John, Jude, Revelation.

The other 19 books are too long for one app and are not here yet. An app
takes from 4 to 14 of the 255 sectors the radio has for apps; the bigger ones
need system 1.0.18 or newer. The branch `new-testament` has an older version
with the whole New Testament in one reader and nine apps that hold its text.

## Also here: SURVIVAL

One more app, not from the Bible: seven chapters of the US Army's survival
manual FM 21-76 (a public-domain work of the US government): introduction,
survival kits, shelters, water, firecraft, tropical survival and signaling.
It opens on a cover, then lists chapters, sections and paragraphs. Text only:
the manual's figures are not in the app. It has run in the emulator, not yet
on a radio.

![SURVIVAL in the emulator](docs/survival-screens.png)

## Installing

Open [this link](https://megathelegend.github.io/Open-UV5R-Mini/remote.html?add=kuydigital/uv5r-mini-kjv-bible)
in Chrome, add the repository, connect the radio, and install the books you
want. Each app is named KJV and its book (KJV PROVERBS, KJV JOHN, KJV 1 COR, ...).

## Keys

In the list: UP and DOWN move, MENU opens or closes a chapter, or opens the
text at a verse, a number jumps to that verse or chapter, EXIT goes up a
level. While reading: UP and DOWN turn the page, 2 and 8 go a verse back or
on, 4 and 6 a chapter, EXIT returns to the list.

## Working on it

See `CLAUDE.md` for how it is built and tested, and for what is not tested.
The text comes from https://github.com/aruljohn/Bible-kjv (King James
Version, public domain) through `tools/pack.py` and `tools/mkbooks.py`.

`docs/karpathy-guidelines.md` is from
[forrestchang/andrej-karpathy-skills](https://github.com/forrestchang/andrej-karpathy-skills) (MIT).
`.claude/skills/` is from [mattpocock/skills](https://github.com/mattpocock/skills)
(MIT, licence text in `.claude/skills/LICENSE-mattpocock-skills`).
