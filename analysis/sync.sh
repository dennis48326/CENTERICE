#!/bin/bash
# sync.sh rec <name> <ticks> [ENV=v..]          record a match played by random buttons (NHL_SYNC_RECORD; analysis/sync/<name>.*)
# sync.sh play <name> <copies> <tag> [ENV=v..]  play it back in so many copies at once and compare
cd "$(dirname "$0")/.."; W=$(cygpath -m "$PWD")/analysis/sync; mkdir -p $W; X=nhl2k5/build/RelWithDebInfo/CenterIce.exe; export RECOMP_MUTE=1 NHL_LIVE=
prof() { mkdir -p $1; for d in UDATA TDATA; do [ -d $1/$d ] || cp -r saves/$d $1/; done; }     # the same profile for every run
c=$1; n=$2; k=$3; shift 3
if [ $c = rec ]; then
  prof $W/$n.s; rm -f $W/$n.pad
  printf '%s\n' wait:7500 start wait:3000 start wait:3000 start wait:3000 start wait:3000 start wait:3000 a wait:4000 right wait:1500 a wait:5000 start wait:5000 start wait:4000 a wait:10000 random:${SEED:-7} > $W/$n.pad
  env RECOMP_SAVE_DIR=$W/$n.s NHL_SYNC_TICKS=$k NHL_SYNC_RECORD=$W/$n.bin NHL_PAD_FILE=$W/$n.pad "$@" timeout -k 5 ${LIMIT:-900} $X --no-launcher > $W/$n.log 2>&1; echo "exit $?"
  grep SYNC $W/$n.log | grep -v ' draw ' | tail -${TAIL:-25}
else
  t=$1; shift
  for i in $(seq $k); do prof $W/$n-$t$i.s; rm -f $W/$n-$t$i.pad; printf '%s\n' wait:7500 start wait:1500 start wait:1500 start wait:1500 start > $W/$n-$t$i.pad
    env RECOMP_SAVE_DIR=$W/$n-$t$i.s NHL_SYNC_PLAY=$W/$n.bin NHL_PAD_FILE=$W/$n-$t$i.pad $(for v in "$@"; do echo "${v//@/$i}"; done) timeout -k 5 ${LIMIT:-900} $X --no-launcher > $W/$n-$t$i.log 2>&1 & sleep 3; done; wait
  for i in $(seq $k); do echo "--- $i"; grep SYNC $W/$n-$t$i.log | grep -v ' draw \| wait \| seed \| at tick' | tail -${TAIL:-25}; done
fi
