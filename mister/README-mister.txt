Touhou 6: the Embodiment of Scarlet Devil for MiSTer (Pinedra Collection), version @VERSION@
==========================================================================================

NEEDS: a MiSTer with Pinedra Collection 20261213c or later, and your own copy of Touhou 6
version 1.02h. None of the game's data files are included.

1. INSTALL: Pinedra Collection installs this package itself. By hand: copy
   th06-mister-@VERSION@.tar.gz and th06_setup.sh into the Scripts folder on the SD card, then in
   the MiSTer menu open Scripts and pick th06_setup. It puts the files in place and adds the game
   to the menu.

2. ADD YOUR GAME FILES. From your game's folder on your PC, copy into games/th06/:
     紅魔郷CM.DAT  紅魔郷ED.DAT  紅魔郷IN.DAT  紅魔郷MD.DAT  紅魔郷ST.DAT  紅魔郷TL.DAT
                  the game itself: all six, with their Japanese names unchanged
     bgm          the music: the whole folder (th06_01.wav ... th06_17.wav)
   Nothing else is needed (not the .exe files or the DLLs).
   The Steam edition does not work: its files are a different kind the port cannot read.

3. CHECK (optional): in the MiSTer menu, open Scripts and pick kimch_ports_setup. It checks your
   game files and says what is missing.

4. PLAY: pick _Other > Touhou 6 (Pinedra).

UPDATING: Pinedra Collection updates the package; by hand, run the newer th06_setup.sh with the
newer package beside it (your game files, settings, scores and replays stay). If you switch MiSTer
to another ini, pick kimch_ports_setup once while that ini is in use.

PROBLEMS: when the game fails to start or stops with an error, its log is kept as
games/th06/last-problem.log on the card: send it and say what you did. RELEASE_NOTES.md in
games/th06 lists what works and what is known not to.

CREDITS AND LICENCES (games/th06/licenses/THIRD-PARTY.txt names each part, its licence and source):
  The game program is EoSD-portable, the portable port of the Touhou 6 decompilation by
  GensokyoClub and its contributors (github.com/GensokyoClub/th06; the decompilation is CC0, its
  portable branch GPL 3.0), with kimchiman52's MiSTer changes; GPL 3.0. Its source is
  th06-mister-@VERSION@-source.zip, published with this package.
  MiSTer_TH06 is a modified MiSTer Main (MiSTer-devel/Main_MiSTer), AGPL 3.0; its source is in
  games/th06/licenses/agpl. libGL.so.1 is the Pinedra GPU driver (LGPL 3.0); SDL2, SDL2_image and
  SDL2_ttf are zlib; FreeType is under the FreeType License; the fonts are Noto Sans CJK and Noto Sans
  (SIL OFL 1.1). The translations are by the contributors of Touhou Patch Center (thpatch.net):
  games/th06/licenses/Translations-thpatch.txt.
