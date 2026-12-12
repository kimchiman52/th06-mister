#!/bin/sh
# mister/board_run.sh: one short th06 start on sb's MiSTer. Takes the shared lock only through the MBAACC lanes'
# board_take.sh (short), runs the th06 already copied to /media/fat/th06-test for SECS seconds with frame captures
# (SHOTS, the TH06_SHOT frames), fetches them into LANE_DIR/board-shots, and gives back as sess.sh does (load
# menu.rbf, rm -r BOARD_LOCK, want files removed), also on a signal. LANE_DIR default: scratch/lane-th06Port.
M=/home/kimch/Developer/mbaacc-decomp/scratch/mister/ms.sh
T=/media/fat/mbaacc-test; K=/media/fat/th06-test; LANE=th06Port; SECS=${SECS:-40}
HERE=${LANE_DIR:-/home/kimch/Developer/th06/scratch/lane-th06Port}; LOG=$HERE/PROGRESS.log
give() {
    timeout 60 sh $M "rm -f $T/BOARD_WANT_SHORT_$LANE $T/BOARD_WANT_LONG_$LANE; p=\$(pidof th06); [ -n \"\$p\" ] && { kill -TERM \$p; sleep 2; kill -KILL \$p 2>/dev/null; }; echo load_core /media/fat/menu.rbf > /dev/MiSTer_cmd; sleep 6; [ \"\$(cat $T/BOARD_LOCK/owner 2>/dev/null)\" = $LANE ] && rm -r $T/BOARD_LOCK && echo RELEASED; cat /tmp/CORENAME; echo; cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq" >> $LOG 2>&1
    echo "$(date '+%F %T') board give ($LANE)" >> $LOG
}
n=0
while :; do
    r=$(timeout 60 sh $M "sh $T/board_take.sh $LANE short" 2>&1)
    case "$r" in *TAKEN*) break;; esac
    n=$((n+1)); [ $n -gt 120 ] && { echo "$(date '+%F %T') NO TAKE after 60 min: $r" >> $LOG; timeout 30 sh $M "rm -f $T/BOARD_WANT_SHORT_$LANE"; exit 1; }
    sleep 30
done
trap 'give; exit 1' INT TERM HUP
echo "$(date '+%F %T') board TAKEN ($LANE): $(echo $r | tr '\n' ' ')" >> $LOG
timeout $((SECS + 60)) sh $M "cd $K && rm -rf shots && mkdir shots && cat /tmp/CORENAME && echo && \
  LD_LIBRARY_PATH=/media/fat/pinedra/lib SDL_VIDEO_GL_DRIVER=/media/fat/games/mbaacc/libmbaa/libGL.so.1 PND_MSAA=0 PND_SPLASH=0 \
  TH06_RENDERER=\${TH06_RENDERER:-ff} TH06_SHOT=${SHOTS:-300,900,1800} TH06_SHOT_DIR=$K/shots timeout -s TERM $SECS $K/th06 > run.out 2>&1; \
  echo rc=\$?; tail -30 run.out; cat log.txt; ls -la shots" > $HERE/board-run.out 2>&1
mkdir -p $HERE/board-shots
timeout 120 sh $M "cd $K/shots && tar cf - ." | tar xf - -C $HERE/board-shots
trap - INT TERM HUP
give
echo BOARD RUN DONE
