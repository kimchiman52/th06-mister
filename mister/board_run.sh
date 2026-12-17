#!/bin/sh
# mister/board_run.sh: one short th06 session on sb's MiSTer. Takes the shared lock only through the MBAACC lanes'
# board_take.sh (short), runs the th06 in /media/fat/th06-test for SECS seconds, fetches what it made into
# LANE_DIR/board-shots and LANE_DIR/board-run.out, and gives back as sess.sh does (load menu.rbf, rm -r BOARD_LOCK,
# want files removed), also on a signal.
#   LANE        the lane's name for the lock (default th06Port)    LANE_DIR  the lane folder (default scratch/lane-LANE)
#   SECS        the game's run time (default 40)                   SHOTS     TH06_SHOT frames (default 300,900,1800)
#   GAME_ENV    more NAME=value settings for the game (TH06_KEYS, TH06_FRAMESTATS, ...), spaces between
#   PAD         padtest.py steps, run on the board beside the game (mister/padtest.py, copied with PRE or before)
#   PRE         a command run here once the board is taken, before the game (an upload: ms.sh is $M)
#   RUN         the game's start command on the board (default ./th06)
#   LONG=1      a long session (board_take.sh's long want: over 5 minutes)
M=${MS:-$HOME/Developer/mbaacc-decomp/scratch/mister/ms.sh}
T=/media/fat/mbaacc-test; K=/media/fat/th06-test; LANE=${LANE:-th06Port}; SECS=${SECS:-40}
HERE=${LANE_DIR:-$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)/../scratch/lane-$LANE}; LOG=$HERE/PROGRESS.log
export M
give() {
    timeout 60 sh $M "rm -f $T/BOARD_WANT_SHORT_$LANE $T/BOARD_WANT_LONG_$LANE; for p in /proc/[0-9]*; do case \"\$(tr \"\\\\0\" \" \" < \$p/cmdline 2>/dev/null)\" in \"python3 $K/padtest.py\"*) kill \${p#/proc/};; esac; done; rm -f $K/pad.pid; p=\$(pidof th06); [ -n \"\$p\" ] && { kill -TERM \$p; sleep 2; kill -KILL \$p 2>/dev/null; }; echo load_core /media/fat/menu.rbf > /dev/MiSTer_cmd; sleep 6; [ \"\$(cat $T/BOARD_LOCK/owner 2>/dev/null)\" = $LANE ] && rm -r $T/BOARD_LOCK && echo RELEASED; cat /tmp/CORENAME; echo; cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq" >> $LOG 2>&1
    echo "$(date '+%F %T') board give ($LANE)" >> $LOG
}
MODE=short; [ -n "$LONG" ] && MODE=long
n=0
while :; do
    r=$(timeout 60 sh $M "sh $T/board_take.sh $LANE $MODE" 2>&1)
    case "$r" in *TAKEN*) break;; esac
    n=$((n+1)); [ $n -gt 120 ] && { echo "$(date '+%F %T') NO TAKE after 60 min: $r" >> $LOG; timeout 30 sh $M "rm -f $T/BOARD_WANT_SHORT_$LANE $T/BOARD_WANT_LONG_$LANE"; exit 1; }
    sleep 30
done
trap 'give; exit 1' INT TERM HUP
echo "$(date '+%F %T') board TAKEN ($LANE): $(echo $r | tr '\n' ' ')" >> $LOG
if [ -n "$PRE" ]; then
    sh -c "$PRE" >> $HERE/board-pre.out 2>&1
    echo "$(date '+%F %T') PRE done: $?" >> $LOG
fi
padcmd=
[ -n "$PAD" ] && padcmd="PAD_LIFE=$((SECS + 10)) python3 $K/padtest.py $PAD > $K/pad.out 2>&1 & echo \$! > $K/pad.pid;"
timeout $((SECS + 90)) sh $M "cd $K || exit 1; rm -rf shots pad.out run.out; mkdir shots; cat /tmp/CORENAME; echo; \
  $padcmd \
  LD_LIBRARY_PATH=/media/fat/pinedra/lib SDL_VIDEO_GL_DRIVER=/media/fat/games/mbaacc/libmbaa/libGL.so.1 PND_MSAA=0 PND_SPLASH=0 \
  TH06_RENDERER=\${TH06_RENDERER:-ff} TH06_SHOT=${SHOTS:-300,900,1800} TH06_SHOT_DIR=$K/shots $GAME_ENV timeout -s TERM $SECS ${RUN:-./th06} > run.out 2>&1; \
  echo rc=\$?; sleep 1; [ -f $K/pad.pid ] && kill \$(cat $K/pad.pid) 2>/dev/null; rm -f $K/pad.pid; sleep 1; cat pad.out 2>/dev/null; echo ==== run.out; cat run.out; echo ==== log.txt; cat log.txt; ls -la shots" > $HERE/board-run.out 2>&1
mkdir -p $HERE/board-shots
timeout 120 sh $M "cd $K/shots && tar cf - ." | tar xf - -C $HERE/board-shots
trap - INT TERM HUP
give
echo BOARD RUN DONE
