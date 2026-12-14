#!/bin/bash
# mister/agpl/tests/menu_check.sh [MENU_CPP]: builds menu_render.cpp on the patched menu.cpp (default: the one
# mister/agpl/build-main.sh leaves in build/mister-main/src) and compares the OSD lines it draws with the ones written
# here by hand from sb's order (2026-12-13) and the Pinedra core's CONF_STR (pinedra-confstr.txt):
#   th06 / th07: Button check, Orientation, the core's lines, Restart; on the core's Video page Vsync right after
#     VSync follows, and the core's choices below it still reach the core's own options (its count of them);
#   Animal Crossing (nookery): Volume, D-pad, Button check, then the core's lines; its Video page the core's own.
# The menu_extra lines are set in menu_render.cpp as each game's main program (main/*_main.cpp main()) sets them.
# Seen red once with Vsync's placement after VSync follows broken (it went to the Video page's end, the choices below
# VSync follows reached the wrong core options).
set -u
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
menu=${1:-$root/build/mister-main/src/menu.cpp}
work=$root/build/agpl-test/menu
mkdir -p "$work"
python3 "$here/menu_extract.py" "$menu" "$work" &&
    g++ -std=c++17 -w -I"$work" -I"$(dirname "$menu")" -o "$work/menu_render" "$here/menu_render.cpp" || exit 1
bad=0
want() { # GAME: the expected lines on stdin
    "$work/menu_render" "$here/pinedra-confstr.txt" $1 | sed 's/ <$//' | tr '\026' '>' > "$work/got-$1.txt"
    if diff "$work/got-$1.txt" - > "$work/diff-$1.txt"; then echo "ok   $1"; else echo "FAIL $1"; cat "$work/diff-$1.txt"; bad=1; fi
}
want th06 <<'X'
== core page (CORE)
| Button check              >|
| Orientation:         normal|
| |
| Video                     >|
| |
||
||
||
||
||
||
||
||
||
| Restart|
|            exit|
core page: choices 4, first core choice 2 -> core's own 0
== Video page (Video)
| |
| Aspect ratio:      Original|
| |
| Analog video:          Auto|
| 15 kHz lines:          Auto|
| 15 kHz refresh:       60 Hz|
| VSync follows:         HDMI|
| Vsync:                  off|
| |
| CRT left/right:           0|
| CRT up/down:              0|
| CRT visible area:      100%|
| CRT flicker filter:     Off|
||
||
|            back|
video choice 0: core's 0
video choice 1: core's 1
video choice 2: core's 2
video choice 3: core's 3
video choice 4: core's 4
video choice 5: Vsync
video choice 6: core's 5
video choice 7: core's 6
video choice 8: core's 7
video choice 9: core's 8
X
want nookery <<'X'
== core page (CORE)
| Volume:                100%|
| D-pad:          control pad|
| Button check              >|
| |
| Video                     >|
| |
||
||
||
||
||
||
||
||
| Restart|
|            exit|
core page: choices 5, first core choice 3 -> core's own 0
== Video page (Video)
| |
| Aspect ratio:      Original|
| |
| Analog video:          Auto|
| 15 kHz lines:          Auto|
| 15 kHz refresh:       60 Hz|
| VSync follows:         HDMI|
| |
| CRT left/right:           0|
| CRT up/down:              0|
| CRT visible area:      100%|
| CRT flicker filter:     Off|
||
||
||
|            back|
video choice 0: core's 0
video choice 1: core's 1
video choice 2: core's 2
video choice 3: core's 3
video choice 4: core's 4
video choice 5: core's 5
video choice 6: core's 6
video choice 7: core's 7
video choice 8: core's 8
X
exit $bad
