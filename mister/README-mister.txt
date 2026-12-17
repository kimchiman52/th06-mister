Touhou 6: the Embodiment of Scarlet Devil for MiSTer (Pinedra Collection), version @VERSION@
==========================================================================================

NEEDS: a MiSTer (DE10-Nano) with Pinedra Collection 20261213c or later installed
(github.com/pinedra-collection/collection), and your own copy of Touhou 6 v1.02h.
No game files are included: the port runs on the files of the game you own.

1. UNZIP THIS ONTO THE SD CARD, at its top (where the games, _Ports and Scripts folders are).
   That puts in: games/th06 (the game), _Ports/Touhou 6.mgl (the menu entry) and
   Scripts/kimch_ports_setup.sh (the setup, the same file in each of kimchiman52's port zips).

2. ADD YOUR GAME FILES to games/th06/, from your PC's Touhou 6 v1.02h folder. Copy the files and
   the bgm folder as they are; there is no folder to make by hand.
   required:  紅魔郷CM.DAT  紅魔郷ED.DAT  紅魔郷IN.DAT  紅魔郷MD.DAT  紅魔郷ST.DAT  紅魔郷TL.DAT
                          the game itself (all six; keep the Japanese file names as they are)
              bgm/        the music: the folder with th06_01.wav ... th06_17.wav
   Not needed: the .exe files, the DLLs and the rest.
   Only v1.02h's files work. The Steam edition (th06nc.exe with a data folder) has files of
   another kind, which the port cannot read.

3. ONCE: in the MiSTer menu open Scripts and pick kimch_ports_setup. It shows "Touhou 6 is set up"
   (press a button to go back). It adds the game's line to the MiSTer ini you use (a copy of the
   ini is kept beside it) and makes the menu entry. It also checks your game files: a missing
   file, or one that is not v1.02h's, is named there. It sets up all of kimchiman52's ports on the
   card at once.

4. PLAY: pick _Ports > Touhou 6 in the MiSTer menu.

UPDATING: unzip the newer zip over it (your game files, settings, scores and replays stay), then
pick Scripts > kimch_ports_setup once more. If you switch MiSTer to another ini, pick
kimch_ports_setup once while that ini is in use.

CONTROLS: map your pad once with the MiSTer OSD's "Define buttons" (Shot, Bomb, Focus,
Skip, Pause and the directions); the OSD's "Button check" shows what the game sees.
Default pad: A shot, B bomb, L focus, R skip, Start pause, d-pad or left stick moves.
Keyboard: arrows, Z shot, X bomb, Shift focus, Esc pause, Ctrl skip.

SETTINGS: in the core's OSD (vsync, orientation, hitbox, 240p/480i, 15 kHz refresh), saved in
games/th06/th06-mister.cfg. The game's own settings, scores and replays are saved in
games/th06 too.
TURNED SCREEN (tate): the OSD's "Orientation" line (normal / ccw / cw) turns the picture for a
monitor on its side (ccw: turned left, cw: turned right); it applies at Restart. On a CRT, set the
core OSD's "CRT visible area" to about 90% in turned mode, or the score strip and the bottom HUD
row can fall into the overscan.

PROBLEMS: when the game fails to start or stops with an error, its log is kept as
games/th06/last-problem.log on the card: send it and say what you did. RELEASE_NOTES.md in
games/th06 lists what works and what is known not to.

CREDITS AND LICENCES (games/th06/licenses/THIRD-PARTY.txt names each part, its licence and source):
  The game program is EoSD-portable, the portable port of the Touhou 6 decompilation by
  GensokyoClub and its contributors (github.com/GensokyoClub/th06; the decompilation is CC0, its
  portable branch GPL 3.0), with kimchiman52's MiSTer changes; GPL 3.0. Its source is
  th06-mister-@VERSION@-source.zip, published beside this zip.
  MiSTer_TH06 is a modified MiSTer Main (MiSTer-devel/Main_MiSTer), AGPL 3.0; its source is in
  games/th06/licenses/agpl. libGL.so.1 is the Pinedra GPU driver (LGPL 3.0); SDL2, SDL2_image and
  SDL2_ttf are zlib; FreeType is under the FreeType License; the font is Noto Sans CJK (SIL OFL 1.1).
Touhou Project is (c) Team Shanghai Alice; this port is not made or endorsed by them.
