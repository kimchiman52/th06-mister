#!/bin/bash
# @ID@_setup.sh: installs this port from its package for Pinedra Collection, @ID@-mister-<VERSION>.tar.gz (the files
# below the SD card's top: MiSTer_@UP@, games/@ID@/ with MANIFEST and VERSION, Scripts/, _Other/), then sets it up with
# Scripts/kimch_ports_setup.sh, the setup every one of kimchiman52's port packages carries (its PORTS_SETUP_ONLY and
# PORTS_SETUP_MAIN_INI: this port alone, the MiSTer.ini section also when MiSTer uses another ini).
#
#     @UP@_FAT=/media/fat bash @ID@_setup.sh PACKAGE     (as Pinedra Collection runs it; @UP@_FAT: the card's top)
#     Scripts > @ID@_setup                               (from MiSTer's menu: the newest @ID@-mister-*.tar.gz
#                                                          beside this script or at the card's top)
#
# Only the package's files are written (games/@ID@/MANIFEST lists each one's SHA-256 and path), and the files of the
# version before that this one no longer has are taken out. The player's files (the game's own files, saves,
# settings) are never touched. A step that fails prints a line "ERROR: ..." and the exit status is 1.
# The same file in each port's package, mister/collection/setup.sh in its repository, with its name put in.
ID=@ID@
UP=@UP@
FATVAR=${UP}_FAT
FAT=${!FATVAR:-/media/fat}
GAME=$FAT/games/$ID
STAGE=$FAT/.${ID}_stage

say() { echo "$*"; }
fail() {
    say "ERROR: $*"
    rm -rf "$STAGE"
    exit 1
}
# a manifest's paths ("SHA256  PATH" lines): each relative, below FAT, none climbing out
paths() { cut -c67- "$1" | grep -v -e '^/' -e '\.\.' -e '^$'; }
# a kimch_ports_setup.sh's VERSION= (20261219a ...)
setup_ver() { sed -n 's/^VERSION=\([0-9a-z]*\)$/\1/p' "$1" 2> /dev/null | head -n 1; }

say "$ID: the Pinedra Collection package's setup"
pkg=${1:-}
if [ -z "$pkg" ]; then
    # shellcheck disable=SC2012
    pkg=$(ls -t "$(dirname "$0")"/"$ID"-mister-*.tar.gz "$FAT"/"$ID"-mister-*.tar.gz 2> /dev/null | head -n 1)
    [ -n "$pkg" ] || fail "no $ID-mister-*.tar.gz beside this script or at the card's top"
fi
[ -f "$pkg" ] || fail "no package $pkg"
[ -d "$FAT" ] || fail "no folder $FAT"
# the port runs on Pinedra Collection's core: without it nothing is placed
[ -f "$FAT/pinedra/config/Pinedra Collection.rbf" ] ||
    fail "Pinedra Collection is not installed (its core $FAT/pinedra/config/Pinedra Collection.rbf is missing): install Pinedra Collection 20261213c or later first, then run this again. Nothing was placed."
say "Package: $pkg"

rm -rf "$STAGE"
mkdir -p "$STAGE" && tar -xzf "$pkg" -C "$STAGE" || fail "the package could not be unpacked into $STAGE (is the card full?)"
[ -f "$STAGE/games/$ID/MANIFEST" ] || fail "the package has no games/$ID/MANIFEST"
(cd "$STAGE" && sha256sum -c games/$ID/MANIFEST > /dev/null 2>&1) || fail "the package is damaged (a file's SHA-256 differs)"
version=$(cat "$STAGE/games/$ID/VERSION" 2> /dev/null)
if [ -f "$GAME/MANIFEST" ]; then say "Updating $(cat "$GAME/VERSION" 2> /dev/null) to $version."; else say "Installing $version."; fi

paths "$STAGE/games/$ID/MANIFEST" > "$STAGE/new.txt"
[ -f "$GAME/MANIFEST" ] && paths "$GAME/MANIFEST" > "$STAGE/old.txt"
while IFS= read -r p; do
    # the shared setup: a newer copy (another port's) stays
    if [ "$p" = Scripts/kimch_ports_setup.sh ] && [ -f "$FAT/$p" ] &&
        [ "$(setup_ver "$FAT/$p")" \> "$(setup_ver "$STAGE/$p")" ]; then
        say "Scripts/kimch_ports_setup.sh $(setup_ver "$FAT/$p") kept (newer than this package's)"
        continue
    fi
    # each file put in place, the old one taken out first (a rename over a file leaks space on exFAT)
    mkdir -p "$(dirname "$FAT/$p")" && rm -f "$FAT/$p" && mv "$STAGE/$p" "$FAT/$p" || fail "$p could not be written"
done < "$STAGE/new.txt"
# the files of the version before that this one doesn't have
[ -f "$STAGE/old.txt" ] && grep -vxF -f "$STAGE/new.txt" "$STAGE/old.txt" | while IFS= read -r p; do
    rm -f "$FAT/$p" && say "Removed $p (not in this version)."
done
# a main program an install before put in the game's folder (games/<ID>/MiSTer_*): taken out, as this package's is at
# the card's top
for f in "$GAME"/MiSTer_*; do
    [ -f "$f" ] && [ -f "$FAT/MiSTer_$UP" ] && rm -f "$f" && say "Removed games/$ID/$(basename "$f") (now MiSTer_$UP at the card's top)."
done
chmod +x "$FAT/MiSTer_$UP" "$FAT/Scripts/kimch_ports_setup.sh" "$FAT/Scripts/${ID}_setup.sh" 2> /dev/null
# the manifest last: the install counts as done only with it (Pinedra Collection's check)
mv "$STAGE/games/$ID/MANIFEST" "$GAME/MANIFEST" || fail "games/$ID/MANIFEST could not be written"
rm -rf "$STAGE"
sync

PORTS_SETUP_FAT=$FAT PORTS_SETUP_ONLY=$ID PORTS_SETUP_MAIN_INI=1 bash "$FAT/Scripts/kimch_ports_setup.sh" ||
    { say "$ID's setup did not finish: see the ERROR line above."; exit 1; }
say "Done: $ID $version."
