# KJV Bible for Open UV-5R Mini

A King James Bible reader app for the
[Open UV-5R Mini](https://megathelegend.github.io/Open-UV5R-Mini/) firmware,
by Oliver Kuy.

Status: the text packer and the reader's core (lookup, unpacking, screen lines)
work in PC tests. There is no radio app yet, and nothing has run on a radio.
The text is the New Testament, Psalms and Proverbs, to be kept on the radio's
external flash. How it is stored there safely is open: see `CLAUDE.md` and
[issue 250](https://github.com/MegaTheLEGEND/Open-UV5R-Mini/issues/250).

## What is here

- `tools/pack.py`, `src/`, `tests/`: the packer, the reader's core and its PC
  test. Run `tests/run.sh PATH_TO_Bible-kjv`.
- `CLAUDE.md`: the firmware's rules and limits for Claude Code, and the open
  design question.
- `docs/karpathy-guidelines.md`: general coding guidelines, from
  [forrestchang/andrej-karpathy-skills](https://github.com/forrestchang/andrej-karpathy-skills) (MIT).
- `.claude/skills/`: `tdd`, `diagnosing-bugs`, `prototype`, `grill-me` and
  `grilling`, from [mattpocock/skills](https://github.com/mattpocock/skills)
  (MIT, licence text in `.claude/skills/LICENSE-mattpocock-skills`).

Open this folder in Claude Code and the guidelines and skills load by themselves.
