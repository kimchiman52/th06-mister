#!/bin/bash
# th06_setup.sh: sets up Touhou 6 (games/th06) on a MiSTer with Pinedra Collection, with nothing but the MiSTer's menu.
# Run once from MiSTer's own menu: Scripts > th06_setup (the zip's Scripts/th06_setup.sh starts this file; no SSH, no
# typing), and again after picking another MiSTer ini, or after copying a newer zip over the folder. It
#   - adds the section [TH06] main=games/th06/MiSTer_TH06 to the ini MiSTer uses now (MiSTer.ini, or the
#     MiSTer_*.ini / INI/*.ini picked in MiSTer's menu), after a dated copy of that ini (<ini>.th06-<date>.bak);
#     MiSTer then runs MiSTer_TH06 for the entry: the game's OSD pages, and it starts the game
#     (launcher.sh --core), at each pick, so nothing runs at boot and nothing goes into Pinedra Collection's folder;
#   - writes the menu entry _Ports/Touhou 6.mgl: Pinedra Collection's core (pinedra/config/Pinedra Collection, the GPU
#     clock its Settings choose) under the name TH06 (its <setname>: the ini section, the pad map and the OSD
#     settings go by it);
#   - takes out what an install before 2026-12-14 had: its line in linux/user-startup.sh and the launcher it started at
#     boot.
# Needs Pinedra Collection 20261213c or later. Run again it changes nothing that is right already.
NAME="Touhou 6"
SET=TH06
MAINP=MiSTer_TH06
PROG=th06-mister.sh
NEEDS="launcher.sh th06-mister.sh th06 MiSTer_TH06"
port_check() { return 0; }
old_routes() { :; }
files_note() {
    ls "$HERE"/紅魔郷*.DAT > /dev/null 2>&1 ||
        say "Still to do: copy your Touhou 6 v1.02h files (紅魔郷*.DAT and the bgm folder) into games/th06."
}
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
FAT=/media/fat
MENU_DIR=$FAT/_Ports
MGL=$MENU_DIR/$NAME.mgl
COLL="pinedra/config/Pinedra Collection"     # Pinedra Collection's core: the GPU clock its Settings choose
REL=${HERE#$FAT/}
MAINLINE="main=$REL/$MAINP"

say() { echo "$*"; }
fail() {
    echo
    echo "$NAME is NOT set up: $*"
    exit 1
}

# The ini MiSTer uses now: its number is kept in memory (Main_MiSTer user_io.cpp altcfg(): bytes 34 99 BA <n> at
# 0x1FFFFF04), 0 = MiSTer.ini, 1-3 = the MiSTer_*.ini files at the card's top, 4 and on = INI/*.ini (cfg.cpp
# cfg_get_name). Main_MiSTer from 2026-11-21 on (with the INI folder) sorts all the top ones and takes the first 3;
# the ones before take the first 3 the folder lists and sort those: the same with up to 3 such files.
lower_sort() { while IFS= read -r f; do printf '%s\t%s\n' "$(printf '%s' "$f" | tr 'A-Z' 'a-z')" "$f"; done |
    LC_ALL=C sort | cut -f2-; }
top_inis() {
    local all n
    all=$(cd "$FAT" && find . -maxdepth 1 -type f -iname 'MiSTer_*.ini' | sed 's#^\./##')
    n=$(printf '%s' "$all" | grep -c .)
    if [ "$n" -le 3 ] || [ -d "$FAT/INI" ] || strings -n 3 "$FAT/MiSTer" 2> /dev/null | grep -qx INI; then
        printf '%s\n' "$all" | grep . | lower_sort | head -n 3
    else
        printf '%s\n' "$all" | grep . | head -n 3 | lower_sort
    fi
}
active_ini() {
    local w n
    w=$(devmem 0x1FFFFF04 32 2> /dev/null | tr 'a-z' 'A-Z')
    n=0
    case "$w" in 0X??BA9934) n=$((16#${w:2:2})) ;; esac
    if [ "$n" -eq 0 ]; then echo MiSTer.ini; return; fi
    if [ "$n" -le 3 ]; then
        top_inis | sed -n "${n}p"
        return
    fi
    [ -d "$FAT/INI" ] && (cd "$FAT/INI" && find . -maxdepth 1 -type f -iname '*.ini' | sed 's#^\./#INI/#') |
        lower_sort | sed -n "$((n - 3))p"
}

say "$NAME for MiSTer (Pinedra Collection's core): setting up $HERE"
case $HERE in "$FAT"/*) ;; *) fail "the folder must be on the SD card ($FAT), it is $HERE" ;; esac
case $HERE in *' '*) fail "the folder's path has a space: $HERE" ;; esac
[ -f "$FAT/$COLL.rbf" ] || fail "Pinedra Collection is not installed (its core $FAT/$COLL.rbf is missing).
Install Pinedra Collection 20261213c or later first (github.com/pinedra-collection/collection), then run this again."
for f in $NEEDS; do
    [ -f "$HERE/$f" ] || fail "$HERE/$f is missing: copy the whole games/$(basename "$HERE") folder from the zip again."
done
chmod +x $(for f in $NEEDS; do echo "$HERE/$f"; done) 2> /dev/null
printf '%s|%s\n' "$SET" "$PROG" > "$HERE/launcher.txt"
port_check || exit 1

# an install before 2026-12-14: its boot line and boot daemon (it started the game), and older routes
"$HERE/launcher.sh" --stop > /dev/null 2>&1
"$HERE/launcher.sh"
grep -qF "[pinedra-port $HERE]" "$FAT/linux/user-startup.sh" 2> /dev/null && fail "the old line in linux/user-startup.sh could not be taken out"
old_routes

# the menu entry: Pinedra Collection's core under our name (MiSTer keeps the pad's mapping, the OSD's settings and
# the MiSTer.ini section by it)
mkdir -p "$MENU_DIR"
printf '%s\n' '<mistergamedescription>' "  <rbf>$COLL</rbf>" "  <setname same_dir=\"1\">$SET</setname>" \
    '</mistergamedescription>' > "$MGL.new" && mv "$MGL.new" "$MGL" || fail "$MGL could not be written"

# MiSTer.ini's section for our name, in the ini MiSTer uses now: [SET] main=<our main program>, which shows the
# game's OSD pages and starts the game
INI=$(active_ini)
[ -n "$INI" ] || fail "the ini MiSTer uses now was not found (MiSTer's ini choice $(devmem 0x1FFFFF04 32 2> /dev/null))"
P=$FAT/$INI
crlf=; [ -f "$P" ] && grep -q $'\r$' "$P" && crlf=$'\r'
have=$([ -f "$P" ] && awk -v s="[$SET]" '{ sub(/\r$/, "") } /^\[/ { in_s = (tolower($0) == tolower(s)) } in_s && /^[ \t]*main[ \t]*=/ { print }' "$P")
want_ok=$(printf '%s\n' "$have" | tr -d ' \t' | grep -cxF "$(printf '%s' "$MAINLINE" | tr -d ' \t')")
if [ "$want_ok" -ge 1 ] && [ "$(printf '%s\n' "$have" | grep -c .)" -eq 1 ]; then
    say "$INI has [$SET] already."
else
    if [ -f "$P" ]; then
        b="$P.$(basename "$HERE")-$(date +%Y%m%d-%H%M%S).bak"      # not .ini at the end: never an ini of its own
        cp -p "$P" "$b" || fail "$INI could not be copied"
        say "$INI kept as $(basename "$b")."
    fi
    if [ -n "$have" ]; then
        # the section is there with another main= (an old path): its main= lines out, ours in below its name
        awk -v s="[$SET]" -v line="$MAINLINE" -v cr="$crlf" '
            { t = $0; sub(/\r$/, "", t) }
            /^\[/ { in_s = (tolower(t) == tolower(s)) }
            in_s && t ~ /^[ \t]*main[ \t]*=/ { next }
            { print }
            in_s && tolower(t) == tolower(s) && !done { print line cr; done = 1 }' "$P" > "$P.new" || fail "$INI could not be read"
    else
        { [ -f "$P" ] && cat "$P" && [ -n "$(tail -c 1 "$P")" ] && printf '%s\n' "$crlf"
          printf '%s\n' "$crlf" "[$SET]$crlf" "$MAINLINE$crlf"; } > "$P.new" || fail "$INI could not be written"
    fi
    mv "$P.new" "$P" && sync || fail "$INI could not be written"
    if [ -n "$have" ]; then say "[$SET] in $INI (the ini MiSTer uses now) set to $MAINLINE."
    else say "[$SET] added to $INI (the ini MiSTer uses now)."; fi
fi
sync
say
say "$NAME is set up. Pick it in MiSTer's menu: _Ports > $NAME."
files_note
say "(Using another MiSTer ini later? Pick that ini first, then run this setup again.)"
