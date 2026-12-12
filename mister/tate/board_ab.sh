#!/bin/sh
# One short board session for lane th06Tate: the tate prototype's A/B cost run (compose on in odd 900-frame stretches),
# in /media/fat/th06-test (made here, removed at the end), data linked from games/th06 (the install is not changed).
M=/home/kimch/Developer/mbaacc-decomp/scratch/mister/ms.sh
T=/media/fat/mbaacc-test; K=/media/fat/th06-test; G=/media/fat/games/th06; LANE=th06Tate
HERE=/home/kimch/Developer/th06/scratch/lane-th06Tate; LOG=$HERE/PROGRESS.log
BIN=/home/kimch/Developer/th06/scratch/wt-tate/build/mister/th06
SECS=${SECS:-95}
give() {
    timeout 90 sh $M "rm -f $T/BOARD_WANT_SHORT_$LANE; p=\$(pidof th06); [ -n \"\$p\" ] && { kill -TERM \$p; sleep 2; kill -KILL \$p 2>/dev/null; }; rm -rf $K; echo load_core /media/fat/menu.rbf > /dev/MiSTer_cmd; sleep 6; [ \"\$(cat $T/BOARD_LOCK/owner 2>/dev/null)\" = $LANE ] && rm -r $T/BOARD_LOCK && echo RELEASED; cat /tmp/CORENAME; echo; ls -d $K 2>&1" >> $LOG 2>&1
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
md5=$(md5sum < $BIN | cut -c1-32)
timeout 120 sh $M "mkdir -p $K/shots && cd $K && for f in $G/*.DAT $G/bgm $G/lib $G/fonts $G/NotoSansCJK-Regular.ttc $G/東方紅魔郷.cfg; do ln -s \"\$f\" .; done; cat > th06" < $BIN
got=$(timeout 30 sh $M "md5sum $K/th06 | cut -c1-32; chmod +x $K/th06")
echo "$(date '+%F %T') upload md5 local $md5 board $got" >> $LOG
[ "$got" = "$md5" ] || { give; exit 1; }
for E in off D; do case $E in off) V=TH06_NOTATE=1;; D) V=TH06_TATE=D;; esac
timeout $((SECS + 90)) sh $M "cd $K || exit 1; mkdir -p shots-$E; echo ==== tate $E; \
  PND_MSAA=0 PND_SPLASH=0 PND_FRAMES_AHEAD=1 PND_CPU_MHZ=1000 TH06_SWAP=0 TH06_END_ON_TERM=1 TH06_RENDERER=ff \
  LD_LIBRARY_PATH=$K/lib SDL_VIDEO_GL_DRIVER=$K/lib/libGL.so.1 PND_STATS=300 TH06_FRAMESTATS=300 \
  $V TH06_SEED=1234 TH06_STAGE=6 TH06_DIFFICULTY=3 TH06_INVINCIBLE=1 TH06_POWER=128 TH06_BOMBS=1 \
  TH06_KEYS='120:400:1:20:2,520:20000:1:6:5,1200:20000:2:600:2' TH06_SHOT=1500,2400 TH06_SHOT_DIR=$K/shots-$E \
  timeout -s TERM $SECS ./th06 < /dev/null > run.out 2>&1; echo rc=\$?; cat run.out" > $HERE/board-run4-$E.out 2>&1
done
mkdir -p $HERE/board-shots4
timeout 120 sh $M "cd $K && tar cf - shots-off shots-D" | tar xf - -C $HERE/board-shots4
trap - INT TERM HUP
give
echo BOARD RUN DONE
