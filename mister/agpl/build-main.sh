#!/bin/sh
# mister/agpl/build-main.sh: MiSTer_TH06, the MiSTer main program for th06's menu entry: MiSTer-devel's Main_MiSTer at
# the commit in UPSTREAM beside this script, with main/*.patch applied and main/'s own files added, cross-compiled in
# upstream's own toolchain container (its .devcontainer/Dockerfile, with podman or docker). Taken from the MBAACC
# port's port/mister/agpl/build-main.sh.
# main/: main.patch (the MBAACC port's mbaacc.patch as it is: the hooks: fpga_io's before a core load, the scheduler's
# after the OSD's turn, input_poll's idle wait, menu's lines and pages of the main program's own, joymapping's repeat
# of a button in "Define buttons", osd's buffer read for a picture of the OSD), th06_main.cpp (the program's main, in
# place of upstream's main.cpp) and th06_game.h. Makefile.th06 is upstream's Makefile with the program named
# MiSTer_TH06, main.cpp left out and VDATE the commit's date (upstream's is the build day: git in the container does not
# read the mounted tree).
# Licence: this folder is under the GNU AGPL 3.0 (LICENSE, NOTICE.md), apart from the rest of the port.
#   mister/agpl/build-main.sh            build -> build/mister-main/MiSTer_TH06 (log: build/mister-main/main.log)
#   mister/agpl/build-main.sh --update   move UPSTREAM to upstream's newest master first (git ls-remote), then build;
#                                        a patch that no longer applies stops the build and names its file
#   mister/agpl/build-main.sh --plain    upstream as it is, no patch and none of main/'s files (the baseline)
# The build log's first lines and the program's VDATE record the commit built.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
out=${MISTER_MAIN_BUILD:-$root/build/mister-main}
url=https://github.com/MiSTer-devel/Main_MiSTer.git
img=${MISTER_MAIN_IMAGE:-mister-main-hps}
plain=0
case "${1:-}" in
--update)
    c=$(git ls-remote "$url" refs/heads/master | cut -f1)
    [ -n "$c" ] || { echo "build-main: upstream master not read" >&2; exit 1; }
    echo "$c" > "$here/UPSTREAM"
    echo "build-main: UPSTREAM = $c (upstream master now)" ;;
--plain) plain=1 ;;
'') ;;
*) echo "usage: $0 [--update | --plain]" >&2; exit 2 ;;
esac
commit=$(cat "$here/UPSTREAM")
if command -v podman > /dev/null 2>&1; then dk=podman; else dk=docker; fi

mkdir -p "$out"
src=$out/src
if [ ! -d "$src/.git" ]; then
    git clone -q --filter=blob:none --no-checkout "$url" "$src"
fi
git -C "$src" cat-file -e "$commit^{commit}" 2>/dev/null || git -C "$src" fetch -q origin
git -C "$src" checkout -q -f "$commit"
git -C "$src" clean -q -fdx   # bin too: a whole build each time (~1 min), no object of another build kept
{
    echo "Main_MiSTer $commit ($(git -C "$src" log -1 --format='%cd %s' --date=short))"
    echo "built $(date -Iseconds), plain=$plain"
} > "$out/main.log"
prj=MiSTer
if [ $plain = 0 ]; then
    for p in "$here"/main/*.patch; do
        [ -f "$p" ] || continue
        git -C "$src" apply "$p" || { echo "build-main: $p does not apply to $commit" >&2; exit 1; }
        echo "patch $(basename "$p") applied" >> "$out/main.log"
    done
    for f in "$here"/main/*; do
        case $f in *.patch) ;; *) cp "$f" "$src/" ;; esac
    done
    vdate=$(git -C "$src" log -1 --format=%cd --date=format:%y%m%d)
    sed -e 's/^PRJ = MiSTer$/PRJ = MiSTer_TH06/' \
        -e 's/^CPP_SRC = $(wildcard \*\.cpp)/CPP_SRC = $(filter-out main.cpp,$(wildcard *.cpp))/' \
        -e "s/-DVDATE=.*$/-DVDATE=\\\\\"$vdate\\\\\"/" "$src/Makefile" > "$src/Makefile.th06"
    grep -q '^PRJ = MiSTer_TH06$' "$src/Makefile.th06" && grep -q 'filter-out main.cpp' "$src/Makefile.th06" &&
        grep -q "VDATE=.*$vdate" "$src/Makefile.th06" ||
        { echo "build-main: upstream's Makefile changed: Makefile.th06 not made from it" >&2; exit 1; }
    echo "Makefile.th06: MiSTer_TH06, VDATE $vdate" >> "$out/main.log"
    prj=MiSTer_TH06
fi

if ! $dk image inspect "$img" > /dev/null 2>&1; then
    $dk build -q -t "$img" "$src/.devcontainer" >> "$out/main.log" 2>&1
fi
mk=Makefile; [ $prj = MiSTer ] || mk=Makefile.th06
$dk run --rm -v "$src:/src" -w /src "$img" \
    bash -c "export PATH=\$PATH:\$(echo /usr/local/bin/gcc-arm-*/bin); make -f $mk" >> "$out/main.log" 2>&1 || {
    grep -E "error|Error" "$out/main.log" | head -20
    exit 1
}
cp "$src/bin/$prj" "$out/$prj"
ls -l "$out/$prj"
