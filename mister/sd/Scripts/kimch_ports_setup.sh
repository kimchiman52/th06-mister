#!/bin/bash
# kimch_ports_setup.sh: sets up every one of kimchiman52's MiSTer ports found on the SD card, with nothing but MiSTer's own menu.
# Every port's package (<port>-mister-<version>.tar.gz) carries this same file as Scripts/kimch_ports_setup.sh (a port's
# install keeps a newer copy already on the card: each copy handles any mix of the ports). The package's own
# Scripts/<port>_setup.sh runs it after installing; run it again from MiSTer's menu: Scripts > kimch_ports_setup (after
# picking another MiSTer ini, or to check the ports on the card).
#
# A port is a game folder games/<port>/ with a ports_setup.txt in it (the port's description, read here):
#   NAME   the menu entry's name                       SETS  its MiSTer ini section(s) (the core name / setname)
#   KIND   pinedra: _Other/<NAME> (Pinedra).mgl runs Pinedra Collection's core under the setname (the folder and the
#          name as the other authors' Pinedra ports have theirs); rbf: the port's own core(s)
#          in <folder>/core/, put into the menu folder that holds an older copy (_Other for installs before), else
#          into _Ports
#   MAIN   the main program MiSTer runs for the section (main=; relative to the folder: ../../MiSTer_X at the top)
#   PROG   (pinedra) the program launcher.sh starts       NEEDS  files the port cannot run without
#   OLD_SCRIPTS  Scripts/ files of an install before (one setup script a port): taken out
#   OLD_CORES    (rbf) ("family|file") cores of a release before under another name: replaced like older dates
#   port_check / old_routes / files_note: the port's own steps, if it has any
#   OLD_DIRS     games/ folders of a release before under another name (e.g. "nookery" for games/animal-crossing):
#                before any port is set up, its player files (all but OLD_DROP) are moved into the port's folder
#                (OLD_RENAME: "old|new" names for some of them; a file the port's folder has already, different, is
#                left where it was and named), the rest taken out, and the old folder with it once empty
#   OLD_DROP     the files and folders a release before shipped (paths in the old folder): not moved, taken out
#   OLD_SETS     the MiSTer ini sections (setnames) of a release before, in SETS' order: the ini's section renamed
#                to the new one (its lines kept; with both there, the old one taken out), the core's settings
#                (config/<set>.CFG, config/inputs/<set>_*) renamed, _Ports entries for an old setname taken out
# For every port found: the menu entry, and the section [SET] main=<MAIN> in the ini MiSTer uses now. That ini is
# changed only when a section is missing or names another main program, and then copied once first
# (<ini>.kimch_ports_setup-<date>.bak). A port with something missing is named with what to do; the others are set up.
# Nothing is put in Pinedra's folder and nothing runs at boot.
# A port's own package for Pinedra Collection (Scripts/<port>_setup.sh, which installs its files and then runs this)
# sets two names:
#   PORTS_SETUP_ONLY=<folder>  only games/<folder> is set up (and moved from its OLD_DIRS); a step that fails is also
#                              written as a line "ERROR: ..." and the exit status is 1; the port's own check of the
#                              player's game files (port_check) only says what is missing, it does not stop the setup
#   PORTS_SETUP_MAIN_INI=1     the sections go into MiSTer.ini too when MiSTer uses another ini now (Pinedra
#                              Collection reads MiSTer.ini for them), with its header written exactly [SET]
VERSION=20261220a
export LC_ALL=C     # bytes: a BOM, Japanese file names
FAT=${PORTS_SETUP_FAT:-/media/fat}     # (another root only for a test on a PC)
ONLY=${PORTS_SETUP_ONLY:-}
MAIN_INI=${PORTS_SETUP_MAIN_INI:-}
failed=
# a failed step's line for a package's setup (PORTS_SETUP_ONLY): Pinedra Collection shows "ERROR: " lines to the player
err() { [ -n "$ONLY" ] && printf 'ERROR: %s\n' "${1%%$'\n'*}"; return 0; }
COLL="pinedra/config/Pinedra Collection"     # Pinedra Collection's core: the GPU clock its Settings choose
WORK=/tmp/ports_setup.$$
mkdir -p "$WORK" || { echo "kimch_ports_setup: /tmp is not writable"; exit 1; }
trap 'rm -rf "$WORK"' EXIT
: > "$WORK/ini"; : > "$WORK/inirename"

say() { echo "$*"; }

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

# a file written only when its content changes: put_file <path> (content on stdin)
put_file() {
    cat > "$WORK/put" || return 1
    cmp -s "$WORK/put" "$1" && return 0
    cp "$WORK/put" "$1.new" && mv "$1.new" "$1"
}

# --- rbf ports: the core files ---------------------------------------------------------------------------------
# a core's family: its name without the date (3S-ARM_20261021.rbf -> 3S-ARM; an undated 3S-ARM.rbf is the same
# core, older than any dated one)
rbf_base() { local b=${1%.rbf}; case "$b" in *_[0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9]) b=${b%_*} ;; esac; echo "$b"; }
# the family of a file in the menu: OLD_CORES (ports_setup.txt: "family|file name" of a release before, e.g.
# "Sonic_Mania|Sonic Mania.rbf") first, else rbf_base
fam() { local e; for e in "${OLD_CORES[@]}"; do [ "$1" = "${e#*|}" ] && { echo "${e%%|*}"; return; }; done; rbf_base "$1"; }
where() { if [ "$1" = "$FAT" ]; then echo "the card's top"; else echo "${1#$FAT/}"; fi; }
rbf_date() { local b=${1%.rbf}; case "$b" in *_[0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9]) echo "${b##*_}" ;; *) echo 00000000 ;; esac; }
# the menu folders (the card's top, /media/fat/_*, one level of _* below) holding a core of the family; favourites
# (_@...) not
menu_dirs_with() {
    local base=$1 f n a b c
    { find "$FAT" -maxdepth 1 -type f -name '*.rbf' ! -name menu.rbf
      find "$FAT" -mindepth 2 -maxdepth 3 -type f -name '*.rbf' -path "$FAT/_*"; } 2> /dev/null | while IFS= read -r f; do
        IFS=/ read -r a b c <<< "${f#$FAT/}"
        case "$a" in _@*) continue ;; esac
        if [ -n "$c" ]; then case "$b" in _@*) continue ;; _*) ;; *) continue ;; esac; fi
        n=$(basename "$f")
        [ "$(fam "$n")" = "$base" ] && dirname "$f"
    done | sort -u
}
install_core() {     # <our core file>: into every menu folder with an older copy (that copy out), else into _Ports
    local ours=$1 n base date d f fn have newest dirs
    n=$(basename "$ours"); base=$(rbf_base "$n"); date=$(rbf_date "$n")
    dirs=$(menu_dirs_with "$base")
    if [ -z "$dirs" ]; then
        mkdir -p "$FAT/_Ports" && cp "$ours" "$FAT/_Ports/$n.new" && mv "$FAT/_Ports/$n.new" "$FAT/_Ports/$n" ||
            return 1
        say "  core $n put in _Ports"
        return 0
    fi
    printf '%s\n' "$dirs" | while IFS= read -r d; do
        newest=00000000
        for f in "$d"/*.rbf; do
            fn=$(basename "$f")
            [ "$(fam "$fn")" = "$base" ] || continue
            [ "$(rbf_date "$fn")" \> "$newest" ] && newest=$(rbf_date "$fn")
        done
        if [ "$newest" \> "$date" ]; then
            say "  core $(where "$d"): a newer $base than $n is there, kept"
        elif [ -f "$d/$n" ] && cmp -s "$ours" "$d/$n"; then
            say "  core $n in $(where "$d") already"
        else
            cp "$ours" "$d/$n.new" && mv "$d/$n.new" "$d/$n" || exit 1
            for f in "$d"/*.rbf; do      # the older copies: MiSTer's menu would show the core twice
                fn=$(basename "$f")
                [ "$fn" != "$n" ] && [ "$(fam "$fn")" = "$base" ] && rm -f "$f" && say "  core $(where "$d")/$fn: older, taken out"
            done
            say "  core $n put in $(where "$d") (where it was)"
        fi
    done
}

# --- a release before under another name (OLD_DIRS, OLD_SETS) ------------------------------------------------------
# moves <old>/<rel> into <new>/<rel, renamed>: a folder file by file, a file the new folder has already left where it
# was unless it is the same (then the old copy goes); names a file left in $WORK/left
in_list() { local x; for x in $2; do [ "$x" = "$1" ] && return 0; done; return 1; }
move_tree() {
    local old=$1 new=$2 rel=$3 to e c
    in_list "$rel" "${OLD_DROP:-}" && return 0
    to=$rel
    for e in "${OLD_RENAME[@]}"; do [ "$rel" = "${e%%|*}" ] && to=${e#*|}; done
    if [ -d "$old/$rel" ] && [ ! -L "$old/$rel" ]; then
        mkdir -p "$new/$to" || { echo "$rel" >> "$WORK/left"; return 1; }
        for c in "$old/$rel"/* "$old/$rel"/.[!.]*; do
            [ -e "$c" ] || [ -L "$c" ] || continue
            move_tree "$old" "$new" "$rel/${c##*/}"
        done
        rmdir "$old/$rel" 2> /dev/null
    elif [ ! -e "$new/$to" ]; then
        mv "$old/$rel" "$new/$to" || echo "$rel" >> "$WORK/left"
    elif cmp -s "$old/$rel" "$new/$to"; then
        rm -f "$old/$rel"
    else
        echo "$rel" >> "$WORK/left"
    fi
}
migrate_port() {
    HERE=$1
    local o old c f i n s want
    unset NAME OLD_DIRS OLD_DROP OLD_SETS OLD_RENAME SETS
    OLD_SETS=(); OLD_RENAME=(); SETS=()
    . "$HERE/ports_setup.txt" 2> /dev/null || return 0
    NAME=${NAME:-$(basename "$HERE")}
    for o in ${OLD_DIRS:-}; do
        old=$FAT/games/$o
        case $o in */* | . | ..) continue ;; esac
        [ -d "$old" ] && [ "$old" != "$HERE" ] || continue
        say "$NAME: the install before in games/$o moved into $(basename "$HERE")"
        # its launcher stopped and its boot line (installs before 2026-12-14) taken out, as for the port itself
        [ -x "$old/launcher.sh" ] && { "$old/launcher.sh" --stop > /dev/null 2>&1; "$old/launcher.sh" > /dev/null 2>&1; }
        : > "$WORK/left"
        for c in "$old"/* "$old"/.[!.]*; do
            [ -e "$c" ] || [ -L "$c" ] || continue
            move_tree "$old" "$HERE" "${c##*/}"
        done
        for f in ${OLD_DROP:-}; do
            case $f in /* | *..*) continue ;; esac
            rm -rf "${old:?}/$f"
        done
        rm -f "$old/ports_setup.txt"      # never set up as a port of its own again
        find "$old" -depth -type d -empty -delete 2> /dev/null
        if [ -e "$old" ]; then
            say "  kept in games/$o (games/$(basename "$HERE") has other files of these names; nothing of the game runs from there):"
            find "$old" -type f | sed "s#^$old/#    #" | sort -u | head -n 20
        else
            say "  games/$o taken out"
        fi
    done
    for i in "${!OLD_SETS[@]}"; do
        s=${OLD_SETS[$i]}; want=${SETS[$i]:-}
        [ -n "$s" ] && [ -n "$want" ] && [ "$s" != "$want" ] || continue
        printf '%s\t%s\n' "$s" "$want" >> "$WORK/inirename"
        # the core's settings MiSTer keeps by the name: config/<set>.CFG, config/inputs/<set>_input_*.map ...
        for c in "$FAT/config" "$FAT/config/inputs"; do
            [ -d "$c" ] || continue
            find "$c" -maxdepth 1 -type f \( -iname "$s.*" -o -iname "${s}_*" \) | while IFS= read -r f; do
                n=$(basename "$f")
                n=$want${n:${#s}}
                if [ -e "$c/$n" ]; then rm -f "$f"; say "  ${f#$FAT/}: ${c#$FAT/}/$n is there already, the old one taken out"
                else mv "$f" "$c/$n" && say "  ${f#$FAT/} renamed $n"; fi
            done
        done
        for f in "$FAT"/_Ports/*.mgl; do
            [ -f "$f" ] && grep -qi "<setname[^>]*>$s</setname>" "$f" && rm -f "$f" &&
                say "  _Ports/$(basename "$f") (the entry before, for $s) taken out"
        done
    done
}

# --- one port (run in a subshell: its description's names stay its own) -----------------------------------------
# prints its ini wants to $WORK/ini ("SET<tab>main=..."), its result to $WORK/result
one_port() {
    HERE=$1
    local p f
    unset NAME KIND SETS MAIN PROG NEEDS OLD_SCRIPTS OLD_CORES FORMAT
    OLD_CORES=()
    port_check() { return 0; }
    old_routes() { :; }
    files_note() { :; }
    NAME=$(basename "$HERE")
    notup() { echo "$NAME is NOT set up: $*" >> "$WORK/result"; say "  NOT set up: $*"; err "$NAME is not set up: $*"; exit 1; }
    . "$HERE/ports_setup.txt" || notup "$HERE/ports_setup.txt could not be read"
    NAME=${NAME:-$(basename "$HERE")}
    say "$NAME ($HERE)"
    [ "${FORMAT:-1}" -le 1 ] 2> /dev/null || notup "its ports_setup.txt is newer than this Scripts/kimch_ports_setup.sh: install the newest package of any of the ports (its Scripts/kimch_ports_setup.sh replaces this one)"
    case $HERE in *' '*) notup "the folder's path has a space: $HERE" ;; esac
    [ ${#SETS[@]} -ge 1 ] && [ -n "${MAIN:-}" ] || notup "$HERE/ports_setup.txt names no section or main program"
    case $MAIN in /*) p=$MAIN ;; *) p=$HERE/$MAIN ;; esac
    p=$(cd "$(dirname "$p")" 2> /dev/null && pwd)/$(basename "$p")      # ../../MiSTer_X: the card's top
    case $p in "$FAT"/*) ;; *) notup "its main program $p is not on the SD card" ;; esac
    for f in ${NEEDS:-} ; do
        [ -f "$HERE/$f" ] || notup "$HERE/$f is missing: install the port's package again."
    done
    [ -f "$p" ] || notup "$p is missing: install the port's package again."
    chmod +x "$p" $(for f in ${NEEDS:-}; do echo "$HERE/$f"; done) 2> /dev/null
    if ! port_check; then
        [ -n "$ONLY" ] || notup "see above"
        say "  (the game starts once its files are in place, as above)"
    fi
    case ${KIND:-pinedra} in
    pinedra)
        [ -f "$FAT/$COLL.rbf" ] || notup "Pinedra Collection is not installed (its core $FAT/$COLL.rbf is missing).
  Install Pinedra Collection 20261213c or later first (github.com/pinedra-collection/collection), then run this again."
        printf '%s|%s\n' "${SETS[0]}" "$PROG" | put_file "$HERE/launcher.txt" || notup "$HERE/launcher.txt could not be written"
        # an install before 2026-12-14: its boot line and boot daemon (they started the game)
        if [ -x "$HERE/launcher.sh" ]; then
            lp=$(cat "/tmp/pnd-launcher-$(printf '%s' "$HERE" | md5sum | cut -c1-8).lock" 2> /dev/null)
            [ -n "$lp" ] && { tr '\0' ' ' < "/proc/$lp/cmdline"; } 2> /dev/null | grep -q launcher.sh &&
                "$HERE/launcher.sh" --stop > /dev/null 2>&1
            "$HERE/launcher.sh"
            grep -qF "[pinedra-port $HERE]" "$FAT/linux/user-startup.sh" 2> /dev/null &&
                notup "the old line in linux/user-startup.sh could not be taken out"
        fi
        old_routes
        # the menu entry: Pinedra Collection's core under our name (MiSTer keeps the pad's mapping, the OSD's
        # settings and the ini section by it)
        # under _Other, named "<NAME> (Pinedra)", as the other authors' Pinedra ports have theirs
        mkdir -p "$FAT/_Other"
        printf '%s\n' '<mistergamedescription>' "  <rbf>$COLL</rbf>" "  <setname same_dir=\"1\">${SETS[0]}</setname>" \
            '</mistergamedescription>' | put_file "$FAT/_Other/$NAME (Pinedra).mgl" || notup "_Other/$NAME (Pinedra).mgl could not be written"
        say "  menu entry _Other/$NAME (Pinedra)"
        ENTRY="_Other > $NAME (Pinedra)"
        ;;
    rbf)
        ls "$HERE"/core/*.rbf > /dev/null 2>&1 || notup "$HERE/core has no core (.rbf): install the port's package again."
        old_routes
        : > "$WORK/entry"
        for f in "$HERE"/core/*.rbf; do
            install_core "$f" || notup "the core $(basename "$f") could not be put in the menu"
            menu_dirs_with "$(rbf_base "$(basename "$f")")" | sed "s#^$FAT/##; s#^$FAT\$#card's top#" >> "$WORK/entry"
        done
        ENTRY="$NAME, in the menu: $(sort -u "$WORK/entry" | sed 's/^_//' | tr '\n' ',' | sed 's/,$//; s/,/, /g')"
        ;;
    *) notup "its ports_setup.txt has KIND=$KIND, which this Scripts/kimch_ports_setup.sh does not know: install the newest package of any of the ports (its Scripts/kimch_ports_setup.sh replaces this one)" ;;
    esac
    for f in "${SETS[@]}"; do printf '%s\tmain=%s\n' "$f" "${p#$FAT/}" >> "$WORK/ini"; done
    # the setup script of an install before (Scripts/<port>_setup.sh): this one does its work now
    for f in ${OLD_SCRIPTS:-}; do
        [ -f "$FAT/Scripts/$f" ] && grep -qF -e "$HERE/" $(for o in ${OLD_DIRS:-}; do printf -- '-e %s ' "$FAT/games/$o/"; done) "$FAT/Scripts/$f" && rm -f "$FAT/Scripts/$f" &&
            say "  Scripts/$f (the setup of an install before) taken out"
    done
    files_note
    echo "$NAME is set up: $ENTRY" >> "$WORK/result"
}

say "kimch_ports_setup $VERSION: kimchiman52's MiSTer ports on this SD card"
# a copy of this script under its first name (Scripts/ports_setup.sh, test builds of 2026-12-13): out
grep -qs "sets up every one of s[b].s MiSTer ports" "$FAT/Scripts/ports_setup.sh" && rm -f "$FAT/Scripts/ports_setup.sh" &&
    say "Scripts/ports_setup.sh (this script's first name) taken out"
say
# releases before under another name: moved into their port's folder first (so the old folder is not set up)
# the ports' folders: every games/*/, or games/$ONLY alone
port_dirs() {
    case $ONLY in
    '') for d in "$FAT"/games/*/; do echo "${d%/}"; done ;;
    */* | . | ..) ;;
    *) echo "$FAT/games/$ONLY" ;;
    esac
}
port_dirs > "$WORK/dirs"
while IFS= read -r d; do
    [ -f "$d/ports_setup.txt" ] && grep -q '^OLD_DIRS=' "$d/ports_setup.txt" && ( migrate_port "$d" )
done < "$WORK/dirs"
n=0
while IFS= read -r d; do
    [ -f "$d/ports_setup.txt" ] || continue
    n=$((n + 1))
    ( one_port "$d" ) || failed=1
    say
done < "$WORK/dirs"
if [ $n -eq 0 ]; then
    say "No port found: install a port's package first (it puts games/<port>/ports_setup.txt on the card)."
    err "no games/${ONLY:-<port>}/ports_setup.txt on $FAT"
    exit 1
fi

# the ini MiSTer uses now: each port's section [SET] with its main=, one copy of the ini first if anything changes.
# Read as Main_MiSTer cfg.cpp reads an ini: a CR and a BOM count for nothing, a section's name is the text between
# '[' and the first ']' (ini_get_section), names and keys compare without case, a value ends at ';' and its blanks go
# (ini_getline), the last main= of a section wins (ini_parse_var)
AWKLIB='function sec(t,  i) { sub(/\r$/, "", t); if (NR == 1) sub(/^\357\273\277/, "", t)
        if (t !~ /^\[/) return ""; t = substr(t, 2); i = index(t, "]"); return i ? tolower(substr(t, 1, i - 1)) : "" }
    function hdr(t) { sub(/\r$/, "", t); if (NR == 1) sub(/^\357\273\277/, "", t); return t ~ /^\[/ }
    function ismain(t) { sub(/\r$/, "", t); return tolower(t) ~ /^[ \t]*main[ \t]*=/ }
    function val(t) { sub(/\r$/, "", t); sub(/^[^=]*=/, "", t); sub(/;.*/, "", t); gsub(/^[ \t]+|[ \t]+$/, "", t); return t }'
# ini_apply INI [exact]: the sections into FAT/INI; exact: a section's header line made exactly [SET] (Pinedra
# Collection compares the whole line, MiSTer only the name without case)
ini_apply() {
    INI=$1
    P=$FAT/$INI
    if [ -f "$P" ] && ! cp "$P" "$WORK/ini.cur"; then
        say "$INI could not be read: no section added."
        echo "No port's MiSTer ini section was added ($INI could not be read)." >> "$WORK/result"
        err "$INI could not be read"; failed=1
    else
        [ -f "$P" ] || : > "$WORK/ini.cur"
        crlf=; grep -q $'\r$' "$WORK/ini.cur" && crlf=$'\r'
        # a release before's section under its new name, its lines kept (with both there: the old one out)
        while IFS=$'\t' read -r old set; do
            [ -n "$old" ] || continue
            st=$(awk -v o="$old" -v s="$set" "$AWKLIB"'
                hdr($0) { n = sec($0); if (n == tolower(o)) fo = 1; if (n == tolower(s)) fs = 1 }
                END { print (fo ? (fs ? "both" : "old") : "none") }' "$WORK/ini.cur")
            case $st in
            old)
                awk -v o="$old" -v s="$set" "$AWKLIB"'
                    hdr($0) && sec($0) == tolower(o) { i = index($0, "]"); print "[" s substr($0, i); next }
                    { print }' "$WORK/ini.cur" > "$WORK/ini.next" && mv "$WORK/ini.next" "$WORK/ini.cur"
                say "[$old] in $INI renamed [$set] (its lines kept)." ;;
            both)
                awk -v o="$old" "$AWKLIB"'
                    hdr($0) { in_o = (sec($0) == tolower(o)) }
                    !in_o { print }' "$WORK/ini.cur" > "$WORK/ini.next" && mv "$WORK/ini.next" "$WORK/ini.cur"
                say "[$old] taken out of $INI ([$set] is there)." ;;
            esac
        done < "$WORK/inirename"
        while IFS=$'\t' read -r set line; do
            want=${line#main=}
            # the section's main= values, or "-" for the section with none; nothing when there is no such section
            have=$(awk -v s="$set" "$AWKLIB"'
                hdr($0) { in_s = (sec($0) == tolower(s)); if (in_s) { found = 1 } }
                in_s && ismain($0) { last = val($0); n++ }
                END { if (found) print (n ? last : "-") }' "$WORK/ini.cur")
            if [ -n "${2:-}" ] && [ -n "$have" ]; then
                awk -v s="$set" -v cr="$crlf" "$AWKLIB"'
                    hdr($0) && sec($0) == tolower(s) && !done { t = $0; sub(/\r$/, "", t); sub(/[ \t]+$/, "", t)
                        done = 1; if (t != "[" s "]") { print "[" s "]" cr; next } }
                    { print }' "$WORK/ini.cur" > "$WORK/ini.next" && mv "$WORK/ini.next" "$WORK/ini.cur"
            fi
            if [ "$have" = "$want" ]; then
                say "$INI has [$set] already."
                continue
            fi
            if [ -n "$have" ]; then
                # the section is there: its main= lines out, ours below its name (the first such section)
                awk -v s="$set" -v line="$line" -v cr="$crlf" "$AWKLIB"'
                    hdr($0) { in_s = (sec($0) == tolower(s)) }
                    in_s && ismain($0) { next }
                    { print }
                    in_s && hdr($0) && !done { print line cr; done = 1 }' "$WORK/ini.cur" > "$WORK/ini.next"
                if [ "$have" = - ]; then say "[$set] in $INI: $line added."; else say "[$set] in $INI set to $line."; fi
            else
                { cat "$WORK/ini.cur"; [ -s "$WORK/ini.cur" ] && [ -n "$(tail -c 1 "$WORK/ini.cur")" ] && printf '%s\n' "$crlf"
                  printf '%s\n' "$crlf" "[$set]$crlf" "$line$crlf"; } > "$WORK/ini.next"
                say "[$set] added to $INI."
            fi
            mv "$WORK/ini.next" "$WORK/ini.cur"
        done < "$WORK/ini"
        if { [ -f "$P" ] && ! cmp -s "$WORK/ini.cur" "$P"; } || { [ ! -f "$P" ] && [ -s "$WORK/ini.cur" ]; }; then
            ok=1
            if [ -f "$P" ]; then
                b="$P.kimch_ports_setup-$(date +%Y%m%d-%H%M%S).bak"      # not .ini at the end: never an ini of its own
                cp "$P" "$b" && cmp -s "$P" "$b" && say "$INI kept as $(basename "$b") (its state before)." || ok=
            fi
            if [ -n "$ok" ] && cp "$WORK/ini.cur" "$P.new" && mv "$P.new" "$P"; then
                if [ "$INI" = "${ACTIVE:-}" ]; then say "$INI is the ini MiSTer uses now: its sections are set."
                else say "$INI: its sections are set too (Pinedra Collection reads them there)."; fi
            else
                say "$INI could NOT be written: no section added."
                echo "No port's MiSTer ini section was added ($INI could not be written)." >> "$WORK/result"
                err "$INI could not be written"; failed=1
            fi
        fi
    fi
}
if [ -s "$WORK/ini" ] || [ -s "$WORK/inirename" ]; then
    INI=$(active_ini)
    ACTIVE=$INI
    if [ -z "$INI" ]; then
        say "The ini MiSTer uses now was not found (MiSTer's ini choice $(devmem 0x1FFFFF04 32 2> /dev/null)): no section added."
        [ -n "$MAIN_INI" ] || echo "No port's MiSTer ini section was added." >> "$WORK/result"
    elif [ -n "$MAIN_INI" ] && [ "$INI" = MiSTer.ini ]; then
        ini_apply MiSTer.ini exact
    else
        ini_apply "$INI"
    fi
    # Pinedra Collection's own check reads MiSTer.ini: there too when MiSTer uses another ini (each file once)
    [ -n "$MAIN_INI" ] && [ "$ACTIVE" != MiSTer.ini ] && ini_apply MiSTer.ini exact
fi
sync
say
say "== kimch_ports_setup done"
cat "$WORK/result" 2> /dev/null
say "(Using another MiSTer ini later? Pick that ini in MiSTer's menu first, then run Scripts > kimch_ports_setup again.)"
[ -n "$ONLY" ] && [ -n "$failed" ] && exit 1
exit 0
