# KJV Bible for Open UV-5R Mini

The book of Proverbs (King James Version) as an app for the
[Open UV-5R Mini](https://megathelegend.github.io/Open-UV5R-Mini/) firmware,
by Oliver Kuy.

Status: it runs in the firmware's emulator. It has not been installed on a
radio yet.

![Screens from the emulator](docs/emulator-screens.png)

## The app

`kjv-bible/` is KJV BIBLE: one app of 43 KB with the text inside it. It needs
system 1.0.18 or newer and takes 13 of the 255 sectors the radio has for apps.

The branch `new-testament` has a version with the whole New Testament, which
needs nine more apps that hold its text.

## Installing

Open [this link](https://megathelegend.github.io/Open-UV5R-Mini/remote.html?add=kuydigital/uv5r-mini-kjv-bible)
in Chrome, add the repository, connect the radio, and install KJV BIBLE.

## Keys

In the list: UP and DOWN move, MENU opens or closes a chapter, or opens the
text at a verse, a number jumps to that verse or chapter, EXIT goes up a
level. While reading: UP and DOWN turn the page, 2 and 8 go a verse back or
on, 4 and 6 a chapter, EXIT returns to the list.

## Working on it

See `CLAUDE.md` for how it is built and tested, and for what is not tested.
The text comes from https://github.com/aruljohn/Bible-kjv (King James
Version, public domain) through `tools/pack.py` and `tools/embed.py`.

`docs/karpathy-guidelines.md` is from
[forrestchang/andrej-karpathy-skills](https://github.com/forrestchang/andrej-karpathy-skills) (MIT).
`.claude/skills/` is from [mattpocock/skills](https://github.com/mattpocock/skills)
(MIT, licence text in `.claude/skills/LICENSE-mattpocock-skills`).
