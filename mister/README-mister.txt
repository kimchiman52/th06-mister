Touhou 6: the Embodiment of Scarlet Devil for MiSTer (Pinedra Collection) - TEST BUILD
====================================================================================

NEEDS: a MiSTer (DE10-Nano) with Pinedra Collection 20261213c or later installed.

1. UNZIP THIS ONTO THE SD CARD, at its top (where the games, _Ports and Scripts folders are).
   That puts in: games/th06 (the game), _Ports/Touhou 6.mgl (the menu entry) and Scripts/kimch_ports_setup.sh (the setup, the same file in each of these ports' zips).

2. ADD YOUR GAME FILES to games/th06/ (from your PC's Touhou 6 v1.02h folder):
       紅魔郷CM.DAT  紅魔郷ED.DAT  紅魔郷IN.DAT  紅魔郷MD.DAT  紅魔郷ST.DAT  紅魔郷TL.DAT
       bgm/   (the folder with th06_01.wav ... th06_17.wav, for music)
   Keep the Japanese file names as they are. Not needed: the .exe and DLLs. No game files are included.

3. ONCE: in the MiSTer menu open Scripts and pick ports_setup. It shows "Touhou 6 is set up"
   (press a button to go back). It adds the game's line to the MiSTer ini you use (a copy of the
   ini is kept beside it) and makes the menu entry. It sets up every port of this series that you
   unzipped, in one go: one pick for all of them.

4. PLAY: pick _Ports > Touhou 6 in the MiSTer menu.

UPDATING: unzip the newer zip over it (your game files, settings and saves stay), then pick
Scripts > kimch_ports_setup once more. If you switch MiSTer to another ini, pick kimch_ports_setup once while that ini is in use.

CONTROLS: map your pad once with the MiSTer OSD's "Define buttons" (Shot, Bomb, Focus,
Skip, Pause and the directions); the OSD's "Button check" shows what the game sees.
Default pad: A shot, B bomb, L focus, R skip, Start pause, d-pad or left stick moves.
Keyboard: arrows, Z shot, X bomb, Shift focus, Esc pause, Ctrl skip.

SETTINGS: in the core's OSD (vsync, 240p/480i, 15 kHz refresh), saved in
games/th06/th06-mister.cfg. The game's own settings, scores and replays are saved in
games/th06 too.
TURNED SCREEN (tate): the OSD's Game settings "Orientation" row (normal / ccw / cw) turns the picture for a
monitor on its side (ccw: turned left, cw: turned right); it applies at Restart. On a CRT, set the core OSD's "CRT visible area" to
about 90% in turned mode, or the score strip and the bottom HUD row can fall into the overscan.

PROBLEMS: send the log /tmp/pnd-launcher-*.log (right after it happened, before a reboot)
and say what you did.

Licences: th06 is EoSD-portable, the th06 decompilation's port (GPLv3,
licenses/th06-GPL-3.0.txt); MiSTer_TH06 is a modified MiSTer Main (AGPLv3,
licenses/MiSTer_TH06-AGPL-3.0.txt); libGL is the Pinedra driver (LGPL), libSDL2 / libSDL2_image (zlib); the font is Noto Sans CJK
(SIL OFL 1.1, fonts/LICENSE-NotoSansCJK.txt). Source on request.
Touhou Project is (c) Team Shanghai Alice; this build is not made or endorsed by them.
