#!/bin/bash
# launcher.sh - starts this folder's game on the Pinedra core, once a load. Started by the game's own MiSTer main
# program (MiSTer_<NAME> beside it), which MiSTer runs when the core is loaded under the game's name (the menu
# entry's <setname>; the MiSTer.ini section the folder's setup script adds says main=<that program>). So nothing of
# the port runs at boot or between games, and nothing of it is in Pinedra Collection's folder. Taken from the
# Pinedra SDK's standalone/launcher.sh (its start, its end and its log), without the daemon.
#
#     launcher.sh --core   (the main program, at its start) the program launcher.txt names for the core's name
#                          ("NAME|PROGRAM", PROGRAM relative to this folder, or absolute), started in the background:
#                          ends with 0 -> MiSTer's menu loaded; 75 (the driver's status when the player loaded
#                          another core) -> nothing; anything else is written into the log and the menu loaded.
#                          A launcher of an earlier load of this folder (the core loaded again: Restart) is waited
#                          for: its game leaves within seconds once its core went away.
#     launcher.sh          (the boot line of an install before 2026-12-14 in linux/user-startup.sh) takes that
#                          boot line out and starts nothing
#     launcher.sh --stop   stops a launcher of this folder (an install before's boot daemon too)
# Its log, with the game's output: /tmp/pnd-launcher-<md5 of this folder>.log; a failed start's part of it is kept as
# last-problem.log in this folder (/tmp is gone at the next boot), for the player to send
HERE=$(cd "$(dirname "$0")" && pwd)
TABLE=$HERE/launcher.txt
ID=$(printf '%s' "$HERE" | md5sum | cut -c1-8)
LOCK=/tmp/pnd-launcher-$ID.lock
LOG=/tmp/pnd-launcher-$ID.log
MENU=/media/fat/menu.rbf
STARTUP=/media/fat/linux/user-startup.sh
TAG="[pinedra-port $HERE]"              # the boot line's tag (installs before 2026-12-14): the line and its comment

log() { echo "$(date +%T) $*"; }
mister_cmd() { timeout 5 sh -c "echo '$1' > /dev/MiSTer_cmd" || log "MiSTer_cmd: no answer"; }
corename() { cat /tmp/CORENAME 2> /dev/null; }

# the boot line of an install before (setup scripts until 2026-12-13), and its comment, out of user-startup.sh
boot_line_out() {
    grep -qF "$TAG" "$STARTUP" 2> /dev/null || return 0
    grep -vF -e "$TAG" "$STARTUP" > "$STARTUP.new" && mv "$STARTUP.new" "$STARTUP" && sync &&
        log "the boot line of an install before taken out of $STARTUP"
}

case "${1:-}" in
--stop)
    p=$(cat "$LOCK" 2> /dev/null)
    [ -n "$p" ] && [ -d "/proc/$p" ] && kill "$p" && echo "stopped $p"
    exit 0
    ;;
--core)
    setsid "$0" --run >> "$LOG" 2>&1 < /dev/null &
    exit 0
    ;;
--run) ;;
*)
    boot_line_out >> "$LOG" 2>&1
    exit 0
    ;;
esac

boot_line_out
# one a folder: a launcher of the load before (Restart, the same entry picked again) holds the lock until its game
# has left, which it does within seconds of its core going away; an install before's boot daemon holds it for good
# (until the next boot, which no longer starts it): that one starts the game itself
exec 9>> "$LOCK"
flock -w 20 9 || { log "another launcher keeps $LOCK (an install before's, started at boot): it starts the game"; exit 0; }
echo $$ > "$LOCK"

# launcher.txt's program for a name
lookup() {
    local n p
    [ -f "$TABLE" ] || return 1
    while IFS='|' read -r n p; do
        n=${n%$'\r'} p=${p%$'\r'}
        case "$n" in '' | '#'*) continue ;; esac
        if [ "$n" = "$1" ] && [ -n "$p" ]; then
            case "$p" in /*) echo "$p" ;; *) echo "$HERE/$p" ;; esac
            return 0
        fi
    done < "$TABLE"
    return 1
}

# programs drawing with a Pinedra driver (the only OpenGL on a MiSTer): a process with a libGL mapped
programs() {
    local m
    for m in $(grep -l "libGL.so" /proc/[0-9]*/maps 2> /dev/null); do
        m=${m#/proc/}
        echo "${m%/maps}"
    done
}

# A core just loaded shows its first framebuffer until the program's first frame, and that holds what the program
# before left there (a frame of another size: stripes). Black instead: the framebuffer at the start of the core's
# memory (640 x 480 x 4 bytes at 0x30000000), written through /dev/mem (python3, which the MiSTer has)
blank_screen() {
    python3 -c 'import mmap, os
m = mmap.mmap(os.open("/dev/mem", os.O_RDWR | os.O_SYNC), 640 * 480 * 4, offset=0x30000000)
m.write(bytes(640 * 480 * 4))' 2> /dev/null || log "the screen could not be cleared"
}

name=$(corename)
prog=$(lookup "$name") || { log "$name: not a name of launcher.txt, nothing started"; exit 0; }
# only on a Pinedra core: its own name (MiSTer's /tmp/RBFNAME) starts with Pinedra or p_
case "$(cat /tmp/RBFNAME 2> /dev/null)" in
Pinedra* | p_*) ;;
*) log "$name: the core loaded is $(cat /tmp/RBFNAME 2> /dev/null), not a Pinedra core"; exit 0 ;;
esac
[ -x "$prog" ] || { log "$name: $prog is not there or not executable"; exit 0; }
# a program of the core before (another port's, Pinedra's) leaves by itself (the driver's status 75) within a few
# seconds; up to 5 s for it, then it is stopped
set -- $(programs)
for i in $(seq 50); do
    set -- $(for p in "$@"; do [ -d "/proc/$p" ] && echo "$p"; done)
    [ $# -eq 0 ] && break
    sleep 0.1
done
if [ $# -gt 0 ]; then
    log "$name: stopping $* (still running from before)"
    kill "$@" 2> /dev/null
    sleep 1
    kill -9 "$@" 2> /dev/null
fi
blank_screen
# MiSTer starts one main program from another with the same environment (Main_MiSTer app_restart): after a game whose
# main program sets SDL's for itself (MiSTer_SonicMania and MiSTer_3S-ARM: SDL_VIDEODRIVER=dummy ...), the next main program
# and so this game got it, and an SDL game then had no video ("Direct3D ... failed" in Touhou's log.txt): SDL's
# settings out (the game's start script sets its own)
for v in $(env | sed -n 's/^\(SDL_[A-Za-z0-9_]*\)=.*/\1/p'); do unset "$v"; done
log "starting $prog on $name"
note=/tmp/pnd-gone.$$     # the driver notes there that the core went away
rm -f "$note"
start=$(wc -c < "$LOG" 2> /dev/null || echo 0)   # this run's part of the log begins here
cd "$(dirname "$prog")" && PND_GONE_NOTE=$note "$prog" < /dev/null 9>&-
status=$?
gone=; [ -f "$note" ] && gone=1; rm -f "$note"
log "$prog ended with $status${gone:+ (its core went away)}"
[ $status -eq 75 ] && exit 0
[ -n "$gone" ] && exit 0
[ "$(corename)" = "$name" ] || exit 0       # another core was loaded meanwhile
if [ $status -ne 0 ]; then
    log "$name: failed, back to the menu (the log above has its output)"
    { echo "$(date) $name: $prog ended with $status"; tail -c +$((start + 1)) "$LOG" 2> /dev/null; } > "$HERE/last-problem.log" 2> /dev/null
    sync
fi
mister_cmd "load_core $MENU"
