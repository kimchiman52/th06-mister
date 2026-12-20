#!/bin/bash
# mister/mkzip.sh: the MiSTer release zip, whole, from this tree: what goes in is mister/zip.txt (one line a file or
# folder); nothing is taken from an earlier zip and nothing is patched by hand. Taken from the MBAACC port's
# port/mister/mkzip.sh.
#   mister/mkzip.sh [OUTDIR]   -> OUTDIR (default build/mister-zip):
#       th06-mister-<VERSION>.zip          the release (VERSION: mister/VERSION)
#       th06-mister-<VERSION>.tar.gz       the same files as Pinedra Collection's package (mister/collection/mktar.sh:
#                                          MiSTer_TH06 at the top, Scripts/th06_setup.sh, games/th06/MANIFEST and VERSION)
#       th06-mister-<VERSION>-source.zip   the source of the zip's programs: the paths mister/source.txt lists,
#                                          at this tree's commit (git archive), to be published beside the release (the GPL's corresponding source)
#       stage/                             the zip unpacked
#       source/                            the source zip unpacked, where th06 is built
# The tree must be committed and clean (the source zip is its commit). The programs and libraries (zip.txt's @NAME):
#   @th06               source/'s mister/build-arm.sh DEPS (built from the source zip alone; DEPS: the DEPS variable, else ../deps beside this tree, made by
#                       mister/deps-arm.sh when missing), as built (not stripped)
#   @MiSTer_TH06        mister/agpl/build-main.sh when build/mister-main/MiSTer_TH06 is missing or older than a file
#                       it is built from
#   @libGL.so.1         pinedra-driver (https://github.com/catallo/pinedra-driver) at commit PND_COMMIT below (tag
#   @libSDL2-2.0.so.0   v0.5.81: Pinedra Collection's runtime, which these ports use unmodified), built by its
#   @libSDL2_image-2.0.so.0  ports/runtime/build.sh (podman or docker) into build/mister-libs/PND_COMMIT/, once, from
#                       the checkout PINEDRA_DRIVER (else ~/Developer/pinedra-driver); checked against the md5s below
#   @NotoSans-SemiCondensed.ttf  Noto Sans SemiCondensed (the translations' Latin text: narrower than the CJK font's),
#                       the file LATINFONT names (else Arch's noto-fonts-extra copy), checked against its md5 below
#   @lang/<code>.txt    the language packs (English, Korean, Chinese, French, Spanish; @lang/<code>: a pack's replaced
#                       pictures): mister/lang/thpatch2pack.py run
#                       on thpatch's patch folders as served (THPATCH: the folder holding lang_en/, base_tsa/, ...;
#                       else scratch/lane-thLang/dl/repo/patches in this tree)
#   @NotoSansMonoCJKjp-Regular.otf  Noto Sans Mono CJK JP, the one face of Noto Sans CJK 2.004's collection
#                       (github.com/notofonts/noto-cjk) the game draws its text with, taken out of it by
#                       mister/ttcface.py (face 5, tables unchanged): the collection is the file FONT names (else Arch's
#                       noto-fonts-cjk copy); both checked against their md5s below
# Checks before the zip: every file ports_setup.txt's NEEDS names is there; no file holds this PC's paths; no game
# file (*.DAT, *.wav, *.anm, ...) is in it.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/.." && pwd)
OUT=${1:-$ROOT/build/mister-zip}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
G=th06
PND_COMMIT=f2027714addd65263a162016baf2b29a4475718f
PND_MD5_GL=9a68510d9e5e8efa33ed7735ce9cb348
PND_MD5_SDL=686ee3561834050d5e577a6fc62c4fc9
PND_MD5_IMG=e5a4ea201ef4de10e581adae17084947
FONT=${FONT:-/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc}
FONT_MD5=2b4b13a20e2fbe92faa6b8285c12b368
JPFONT_MD5=fcbf662c52c12b4676b2d7253a9ee410
LATINFONT=${LATINFONT:-/usr/share/fonts/noto/NotoSans-SemiCondensed.ttf}
LATINFONT_MD5=aeb9be05fef8a0e73f603bd205d16406
THPATCH=${THPATCH:-$ROOT/scratch/lane-thLang/dl/repo/patches}
LANGS="en ko zh-hans fr es"
VERSION=$(cat "$HERE/VERSION")
NAME=$G-mister-$VERSION
ZIP=$OUT/$NAME.zip
SRCZIP=$OUT/$NAME-source.zip
ST=$OUT/stage
say() { echo "mkzip: $*"; }
die() { echo "mkzip: $*" >&2; exit 1; }
for t in zip unzip md5sum git podman python3; do command -v $t > /dev/null || die "$t is needed"; done
newer() { [ -n "$(find "$@" -newer "$1" 2> /dev/null | grep -v -x -F "$1" | head -n 1)" ]; }
md5ok() { [ -f "$1" ] && [ "$(md5sum < "$1" | cut -d' ' -f1)" = "$2" ]; }
[ -z "$(git -C "$ROOT" status --porcelain --untracked-files=no)" ] || die "the tree has changes not committed: commit first"
COMMIT=$(git -C "$ROOT" rev-parse HEAD)

# ---- the programs and libraries -------------------------------------------------------------------------------------
DEPS=${DEPS:-$ROOT/../deps}
if [ ! -f "$DEPS/arm/lib/libSDL2_ttf.a" ]; then
    say "the libraries the build links (mister/deps-arm.sh $DEPS; log $OUT/build-deps.log)"
    sh "$HERE/deps-arm.sh" "$DEPS" > "$OUT/build-deps.log" 2>&1 || { tail -n 20 "$OUT/build-deps.log"; die "deps-arm.sh failed"; }
fi
# the source zip first, and the game built from it unpacked: a file the build needs and source.txt leaves out stops here
rm -rf "$SRCZIP" "$OUT/source"
git -C "$ROOT" archive --format=zip --prefix="$NAME-source/" -o "$SRCZIP" "$COMMIT" -- $(grep -v -e '^#' -e '^$' "$HERE/source.txt")
mkdir -p "$OUT/source"
unzip -q "$SRCZIP" -d "$OUT/source"
SRC=$OUT/source/$NAME-source
say "$G (mister/build-arm.sh in $SRC; log $OUT/build-$G.log)"
sh "$SRC/mister/build-arm.sh" "$DEPS" > "$OUT/build-$G.log" 2>&1 || { tail -n 20 "$OUT/build-$G.log"; die "the build of $G from the source zip failed"; }
GAME=$SRC/build/mister/$G

MAIN=$ROOT/build/mister-main/MiSTer_TH06
if [ ! -f "$MAIN" ] || newer "$MAIN" "$HERE/agpl/build-main.sh" "$HERE/agpl/UPSTREAM" "$HERE/agpl/main"; then
    say "MiSTer_TH06 (mister/agpl/build-main.sh)"
    sh "$HERE/agpl/build-main.sh" > "$OUT/build-main.log" 2>&1 || { tail -n 20 "$OUT/build-main.log"; die "build-main.sh failed"; }
fi
grep -q "^Main_MiSTer $(cat "$HERE/agpl/UPSTREAM") " "$ROOT/build/mister-main/main.log" &&
    grep -q "plain=0" "$ROOT/build/mister-main/main.log" || die "build/mister-main is not a build of UPSTREAM with the patch"

LIBS=$ROOT/build/mister-libs/$PND_COMMIT
if ! md5ok "$LIBS/libGL.so.1" $PND_MD5_GL || ! md5ok "$LIBS/libSDL2-2.0.so.0" $PND_MD5_SDL ||
    ! md5ok "$LIBS/libSDL2_image-2.0.so.0" $PND_MD5_IMG; then
    PD=${PINEDRA_DRIVER:-$HOME/Developer/pinedra-driver}
    git -C "$PD" cat-file -e "$PND_COMMIT^{commit}" 2> /dev/null ||
        die "no pinedra-driver checkout with commit $PND_COMMIT at $PD (set PINEDRA_DRIVER)"
    say "Pinedra's runtime (pinedra-driver $PND_COMMIT, ports/runtime/build.sh; log $OUT/build-libs.log)"
    W=$ROOT/build/mister-libs/work
    rm -rf "$W"
    mkdir -p "$W/src" "$W/bin" "$LIBS"
    git -C "$PD" archive "$PND_COMMIT" | tar -x -C "$W/src"
    # its docker run: podman, rootless, the user's own id inside (as docker's -u gives)
    printf '%s\n' '#!/bin/bash' 'if [ "$1" = run ]; then shift; exec podman run --userns=keep-id "$@"; fi' \
        'exec podman "$@"' > "$W/bin/docker"
    chmod 755 "$W/bin/docker"
    PATH=$W/bin:$PATH bash "$W/src/ports/runtime/build.sh" "$W/out" > "$OUT/build-libs.log" 2>&1 ||
        { tail -n 20 "$OUT/build-libs.log"; die "the runtime build failed"; }
    cp "$W/out/runtime/lib/libGL.so.1" "$W/out/runtime/lib/libSDL2-2.0.so.0" "$W/out/runtime/lib/libSDL2_image-2.0.so.0" "$LIBS/"
fi
md5ok "$LIBS/libGL.so.1" $PND_MD5_GL || die "$LIBS/libGL.so.1 is not the pinned file ($PND_MD5_GL)"
md5ok "$LIBS/libSDL2-2.0.so.0" $PND_MD5_SDL || die "$LIBS/libSDL2-2.0.so.0 is not the pinned file ($PND_MD5_SDL)"
md5ok "$LIBS/libSDL2_image-2.0.so.0" $PND_MD5_IMG || die "$LIBS/libSDL2_image-2.0.so.0 is not the pinned file ($PND_MD5_IMG)"
md5ok "$FONT" $FONT_MD5 || die "$FONT is not Noto Sans CJK 2.004's NotoSansCJK-Regular.ttc ($FONT_MD5): set FONT"
JPFONT=$OUT/NotoSansMonoCJKjp-Regular.otf
python3 -I "$HERE/ttcface.py" "$FONT" 5 "$JPFONT"
md5ok "$JPFONT" $JPFONT_MD5 || die "$JPFONT (face 5 of $FONT) is not Noto Sans Mono CJK JP ($JPFONT_MD5)"
md5ok "$LATINFONT" $LATINFONT_MD5 || die "$LATINFONT is not the Noto Sans SemiCondensed the port was tested with ($LATINFONT_MD5): set LATINFONT"
[ -d "$THPATCH/lang_en" ] || die "no thpatch patch folders in $THPATCH: set THPATCH"
mkdir -p "$OUT/lang"
for l in $LANGS; do
    python3 -I "$HERE/lang/thpatch2pack.py" "$THPATCH" $G $l "$OUT/lang/$l.txt" > "$OUT/lang/$l.log" 2>&1 || {
        cat "$OUT/lang/$l.log"; die "the $l language pack was not made"; }
done

built() {
    case $1 in
    th06) echo "$GAME" ;;
    MiSTer_TH06) echo "$MAIN" ;;
    libGL.so.1 | libSDL2-2.0.so.0 | libSDL2_image-2.0.so.0) echo "$LIBS/$1" ;;
    NotoSansMonoCJKjp-Regular.otf) echo "$JPFONT" ;;
    NotoSans-SemiCondensed.ttf) echo "$LATINFONT" ;;
    lang/*.txt) [ -f "$OUT/$1" ] && echo "$OUT/$1" ;;
    lang/*) [ -d "$OUT/$1" ] && echo "$OUT/$1" ;;
    *) return 1 ;;
    esac
}

# ---- the stage: zip.txt's lines ---------------------------------------------------------------------------------
rm -rf "$ST" "$ZIP"
mkdir -p "$ST"
while IFS='|' read -r mode to from; do
    case "$mode" in '' | '#'*) continue ;; esac
    [ -n "$to" ] && [ -n "$from" ] || die "zip.txt: a line without its path in the zip or its source"
    mkdir -p "$(dirname "$ST/$to")"
    if [ "${from#@}" != "$from" ]; then
        f=$(built "${from#@}") || die "zip.txt: no built input $from"
        if [ -d "$f" ]; then
            mkdir -p "$ST/$to"
            cp -R "$f/." "$ST/$to/"
            find "$ST/$to" -type f -exec chmod "$mode" {} +
        else
            cp "$f" "$ST/$to"
            chmod "$mode" "$ST/$to"
        fi
    elif [ -d "$ROOT/$from" ]; then
        mkdir -p "$ST/$to"
        cp -R "$ROOT/$from/." "$ST/$to/"
        find "$ST/$to" -type f -exec chmod "$mode" {} +
    elif [ -f "$ROOT/$from" ]; then
        cp "$ROOT/$from" "$ST/$to"
        chmod "$mode" "$ST/$to"
    else
        die "zip.txt: $from is not in the tree"
    fi
done < "$HERE/zip.txt"
find "$ST" -type d -exec chmod 755 {} +
# the version and the source's commit into the texts that name them
grep -rl -e @VERSION@ -e @COMMIT@ "$ST" | while IFS= read -r f; do
    sed -i -e "s/@VERSION@/$VERSION/g" -e "s/@COMMIT@/$COMMIT/g" "$f"
done

# ---- checks -------------------------------------------------------------------------------------------------------
NEEDS=$(sed -n 's/^NEEDS="\(.*\)"$/\1/p' "$ST/games/$G/ports_setup.txt")
[ -n "$NEEDS" ] || die "ports_setup.txt names no NEEDS"
for n in $NEEDS; do [ -f "$ST/games/$G/$n" ] || die "ports_setup.txt needs $n, which zip.txt does not put in"; done
home=$(grep -rl -a -e '/home/' -e "$ROOT" "$ST" || true)
[ -z "$home" ] || die "a path of this PC in: $home"
game=$(find "$ST" -type f \( -iname '*.dat' -o -iname '*.wav' -o -iname '*.anm' -o -iname '*.ecl' -o -iname '*.std' \
    -o -iname '*.msg' -o -iname '*.rpy' -o -iname '*.exe' -o -iname '*.cfg' \) | sed "s|^$ST/||")
[ -z "$game" ] || die "a game or player file in the zip: $game"

# ---- the zip ----------------------------------------------------------------------------------------------------------
(cd "$ST" && find . -mindepth 1 -maxdepth 1 | sed 's|^\./||' | LC_ALL=C sort | xargs -d '\n' zip -q -r -X "$ZIP")
say "$ZIP: $(unzip -Z1 "$ZIP" | grep -c -v '/$') files, $(wc -c < "$ZIP") bytes, md5 $(md5sum < "$ZIP" | cut -c1-8)"
say "$SRCZIP: commit $COMMIT, $(wc -c < "$SRCZIP") bytes"
bash "$HERE/collection/mktar.sh" "$ST" $G $G MiSTer_TH06 "$VERSION" "$OUT"
