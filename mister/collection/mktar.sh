#!/bin/bash
# mister/collection/mktar.sh STAGE FOLDER ID MAIN VERSION OUT: the package Pinedra Collection installs, made from the
# release zip's stage (STAGE: the zip unpacked, its game in games/FOLDER with its main program MAIN). The same file in
# each of kimchiman52's port repositories.
#   OUT/ID-mister-VERSION.tar.gz, the card's top as the zip's, but:
#     MiSTer_<ID in capitals>   the main program MAIN, at the top (Pinedra Collection looks for it there; it finds
#                               its game in games/ID); none in the game's folder
#     games/ID/                 the zip's games/FOLDER, with VERSION and MANIFEST ("SHA256  PATH" of every other
#                               file of the package, as gibletto's packages have it)
#     Scripts/ID_setup.sh       mister/collection/setup.sh with the id put in (Pinedra Collection runs it:
#                               <ID>_FAT=<card> bash Scripts/ID_setup.sh PACKAGE), beside the zip's
#                               Scripts/kimch_ports_setup.sh, which it runs
#   no README at the top (games/ID/README.txt is the same text)
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
ST=$1 FOLDER=$2 ID=$3 MAIN=$4 VERSION=$5 OUT=$6
UP=$(printf '%s' "$ID" | tr a-z A-Z)
case $ID in *[!a-z0-9_]* | '') echo "mktar: the id $ID is not a shell name's start (<ID>_FAT=...)" >&2; exit 1 ;; esac
[ ${#ID} -le 15 ] || { echo "mktar: the id $ID is longer than Pinedra Collection's 15 characters" >&2; exit 1; }
NAME=$ID-mister-$VERSION
T=$OUT/tar-stage
rm -rf "$T" "$OUT/$NAME.tar.gz"
mkdir -p "$T"
cp -a "$ST/." "$T/"
rm -f "$T"/README-*.txt
[ "$FOLDER" = "$ID" ] || mv "$T/games/$FOLDER" "$T/games/$ID"
mv "$T/games/$ID/$MAIN" "$T/MiSTer_$UP"
sed -e "s/@ID@/$ID/g" -e "s/@UP@/$UP/g" "$HERE/setup.sh" > "$T/Scripts/${ID}_setup.sh"
chmod 755 "$T/Scripts/${ID}_setup.sh" "$T/MiSTer_$UP"
echo "$VERSION" > "$T/games/$ID/VERSION"
chmod 644 "$T/games/$ID/VERSION"
(cd "$T" && find . -type f ! -path "./games/$ID/MANIFEST" | sed 's|^\./||' | LC_ALL=C sort |
    while IFS= read -r f; do sha256sum "$f"; done > "games/$ID/MANIFEST")
tar --sort=name --owner=0 --group=0 --numeric-owner -C "$T" -czf "$OUT/$NAME.tar.gz" .
tar -tzf "$OUT/$NAME.tar.gz" | grep -qx "./Scripts/${ID}_setup.sh" || { echo "mktar: no ./Scripts/${ID}_setup.sh in the package" >&2; exit 1; }
echo "mktar: $OUT/$NAME.tar.gz: $(grep -c . "$T/games/$ID/MANIFEST") files + MANIFEST, $(wc -c < "$OUT/$NAME.tar.gz") bytes, sha256 $(sha256sum < "$OUT/$NAME.tar.gz" | cut -c1-64)"
