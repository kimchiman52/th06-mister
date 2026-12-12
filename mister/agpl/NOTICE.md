# MiSTer main program (mister/agpl)

This folder is a derived work, under the GNU Affero General Public License 3.0 (LICENSE), kept apart from the rest of
the port.

- `build-main.sh` builds MiSTer_TH06 from MiSTer-devel/Main_MiSTer (GPL 3) at the commit in `UPSTREAM`
  (`--update` moves it to upstream's newest master), with `main/*.patch` applied and `main/`'s other files added
  (`--plain`: upstream as it is).
- `main/main.patch` is the MBAACC port's `mbaacc.patch` (its `port/mister/agpl`, AGPL 3.0) unchanged: hooks in
  Main_MiSTer (a function before a core load, one after each turn of the OSD's loop, input_poll's wait when idle,
  pages of the main program's own on the core's OSD page, a button check, a picture of the OSD). The pages follow
  gibletto's `menu_extra` in his MiSTer main programs for Marvel vs. Capcom 2 and Capcom vs. SNK 2 (AGPL 3.0).
- `main/th06_main.cpp`, `main/th06_game.h`: the program's main and what it does for the game, adapted from the MBAACC
  port's `mbaacc_main.cpp` and `mbaacc_game.h`; `tests/main_test.cpp` (`tests/run.sh`) tests the latter on the PC.
- Nothing of the Pinedra SDK is in this folder.
