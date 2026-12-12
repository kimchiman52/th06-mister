#!/bin/sh
# One short board session of tate runs, in /media/fat/th06-test (made here, removed at the end), data linked from
# games/th06 (the install is not changed). Each run is the same seeded stage 6 Lunatic play (shot held, a bomb every
# 10 s, invincible, full power) unless its kind says otherwise; frames saved with TH06_SHOT, and with PSHOT set the
# screen as the core shows it (pinedra_shot.py) that many seconds into each run.
# Env: LANE, HERE (lane folder: log + outputs), BIN (the ARM build: th06), BASE (optional: a second build, th06-base),
# RUN (output tag), RUNS (kinds, below), SECS (each run's length), SHOTS (frames), PSHOT (seconds).
# Kinds: off (BIN, untilted), base (BASE, untilted), right / left (TH06_TATE), right240 / left240 (and PND_240P=1),
# pause-right / pause-left (paused at frame 900, no keys after), D / d (the paused lane's prototype modes).
M=/home/kimch/Developer/mbaacc-decomp/scratch/mister/ms.sh
T=/media/fat/mbaacc-test; K=/media/fat/th06-test; G=/media/fat/games/th06; LANE=${LANE:-th06Tate2}
HERE=${HERE:-/home/kimch/Developer/th06/scratch/lane-$LANE}; LOG=$HERE/PROGRESS.log
BIN=${BIN:-$(cd "$(dirname "$0")/../.." && pwd)/build/mister/th06}; RUN=${RUN:-run}; RUNS=${RUNS:-off right}
SECS=${SECS:-95}; SHOTS=${SHOTS:-1500,2400}
give() {
    timeout 90 sh $M "rm -f $T/BOARD_WANT_SHORT_$LANE; p=\$(pidof th06 th06-base); [ -n \"\$p\" ] && { kill -TERM \$p; sleep 2; kill -KILL \$p 2>/dev/null; }; rm -rf $K; echo load_core /media/fat/menu.rbf > /dev/MiSTer_cmd; sleep 6; [ \"\$(cat $T/BOARD_LOCK/owner 2>/dev/null)\" = $LANE ] && rm -r $T/BOARD_LOCK && echo RELEASED; cat /tmp/CORENAME; echo; ls -d $K 2>&1" >> $LOG 2>&1
    echo "$(date '+%F %T') board give ($LANE)" >> $LOG
}
upload() { # local file, board name
    md5=$(md5sum < $1 | cut -c1-32)
    timeout 120 sh $M "cat > $K/$2" < $1
    got=$(timeout 30 sh $M "md5sum $K/$2 | cut -c1-32; chmod +x $K/$2")
    echo "$(date '+%F %T') upload $2 md5 local $md5 board $got" >> $LOG
    [ "$got" = "$md5" ]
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
timeout 60 sh $M "mkdir -p $K && cd $K && for f in $G/*.DAT $G/bgm $G/lib $G/fonts $G/NotoSansCJK-Regular.ttc $G/東方紅魔郷.cfg; do ln -s \"\$f\" .; done"
upload $BIN th06 || { give; exit 1; }
[ -z "$BASE" ] || upload $BASE th06-base || { give; exit 1; }
KEYS='120:400:1:20:2,520:20000:1:6:5,1200:20000:2:600:2'
for E in $RUNS; do
    X=./th06; V=TH06_NOTATE=1; Y=$KEYS
    case $E in
    base) X=./th06-base ;;
    right | left | D | d) V=TH06_TATE=$E ;;
    right240 | left240) V="TH06_TATE=${E%240} PND_240P=1" ;;
    pause-*) V=TH06_TATE=${E#pause-}; Y='120:400:1:20:2,520:300:1:6:5,900:2:8' ;;
    esac
    P=; [ -n "$PSHOT" ] && P="(sleep $PSHOT; python3 /media/fat/pinedra/pinedra_shot.py - $K/shots-$E/pinedra-shot.png) &"
    timeout $((SECS + 90)) sh $M "cd $K || exit 1; mkdir -p shots-$E; echo ==== $E; $P \
  PND_MSAA=0 PND_SPLASH=0 PND_FRAMES_AHEAD=1 PND_CPU_MHZ=1000 TH06_SWAP=0 TH06_END_ON_TERM=1 TH06_RENDERER=ff \
  LD_LIBRARY_PATH=$K/lib SDL_VIDEO_GL_DRIVER=$K/lib/libGL.so.1 PND_STATS=300 TH06_FRAMESTATS=300 \
  $V TH06_SEED=1234 TH06_STAGE=6 TH06_DIFFICULTY=3 TH06_INVINCIBLE=1 TH06_POWER=128 TH06_BOMBS=1 \
  TH06_KEYS='$Y' TH06_SHOT=$SHOTS TH06_SHOT_DIR=$K/shots-$E \
  timeout -s TERM $SECS $X < /dev/null > run.out 2>&1; echo rc=\$?; sleep 1; cat run.out" > $HERE/board-$RUN-$E.out 2>&1
done
mkdir -p $HERE/board-shots-$RUN
timeout 180 sh $M "cd $K && tar cf - shots-*" | tar xf - -C $HERE/board-shots-$RUN
trap - INT TERM HUP
give
echo BOARD RUN DONE
