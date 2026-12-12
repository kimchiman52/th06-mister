#!/bin/sh
# pcrun.sh TAG TURN SECS SHOTS [VAR=val...]: the host build in pc/, seeded stage 6 Lunatic unless STAGE vars given,
# shots into pc/TAG/ turned upright (TURN right|left|off)
P=${PCDIR:?the run folder: the DATs, bgm, a font and the cfg linked in}
TAG=$1; TURN=$2; SECS=$3; SHOTS=$4; shift 4
mkdir -p $P/$TAG
cd $P || exit 1
[ -n "$CFG" ] && cp "$CFG" .
env SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy TH06_RENDERER=ff TH06_TATE=$TURN TH06_SEED=1234 \
  TH06_STAGE=6 TH06_DIFFICULTY=3 ${INV:-TH06_INVINCIBLE=1} TH06_POWER=128 TH06_BOMBS=1 \
  TH06_KEYS='120:400:1:20:2,520:20000:1:6:5,1200:20000:2:600:2' TH06_SHOT=$SHOTS TH06_SHOT_DIR=$P/$TAG "$@" \
  timeout $SECS ${BIN:?the host build} > $P/$TAG/run.out 2>&1
[ "$TURN" = off ] || python3 "$(dirname "$0")/upright.py" $TURN $P/$TAG/*.bmp
ls $P/$TAG
