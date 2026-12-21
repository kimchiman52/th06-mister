# Touhou 6 for MiSTer, version @VERSION@

The first public release of Touhou 6: the Embodiment of Scarlet Devil on the MiSTer (DE10-Nano), drawn by the
Pinedra GPU core (Pinedra Collection). It is the Touhou 6 decompilation's portable port, built for the MiSTer's ARM.

## What works

- Two ways to install: the zip with Scripts > kimch_ports_setup, or the package th06-mister-@VERSION@.tar.gz that
  Pinedra Collection installs with its own setup (Scripts/th06_setup.sh, MiSTer_TH06 at the card's top). Either way
  kimch_ports_setup writes the [TH06] section into the ini MiSTer uses, and into MiSTer.ini as well when that is
  another file.
- The game from your own v1.02h files: menus, stages 1 to 6 and Extra played on the MiSTer.
- 60 fps in the heaviest play measured (stage 6 Lunatic and Extra, full power, shot held, bombing).
- Music from the game's WAV files with the game's loop points, and the sound effects.
- Japanese text in the Noto Sans CJK font.
- OSD "Language": Japanese (the game as it is), English, Korean, Chinese, French or Spanish text from the thpatch
  community translations (dialogue, names, titles, endings, music room), switched while the game runs. The
  translations are the work of the Touhou Patch Center contributors (thpatch.net): licenses/Translations-thpatch.txt.
- The MiSTer pad as the game's controller ("Define buttons", "Button check" on the OSD), and a keyboard.
- CRT output: 480i and 240p at 15 kHz, run at the analog output's 59.94 Hz with frames paced to the CRT's fields.
- Turned screen (tate) for a monitor on its side: OSD "Orientation" normal / ccw / cw.
- Optional focus hitbox marker (OSD "Hitbox", off by default; drawing only, game and replays unchanged).

## Known issues

- Bombing in the stage 6 Sakuya fight can drop to about 59 fps for a moment.
- Turned (tate) mode on a CRT: a few frames a stage are shown twice, after the heaviest scenes.
- Music plays from the WAV files only: this build has no MIDI output.
- The Steam edition's files cannot be read: only v1.02h's work.

## Install

See README.txt (the same text as README-th06.txt at the zip's top): unzip onto the SD card, copy your six
紅魔郷*.DAT files and the bgm folder into games/th06, run Scripts > kimch_ports_setup once, play from
_Other > Touhou 6 (Pinedra).
