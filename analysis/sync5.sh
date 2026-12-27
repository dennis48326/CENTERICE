#!/bin/bash
# sync5.sh <name> <tag> <load seconds>   play a recording back in five differently set up copies at once, every CPU core kept busy
cd "$(dirname "$0")/.."; n=$1; t=$2; i=0
[ ${3:-0} -gt 0 ] && python analysis/synchot.py $3 &
for v in "NHL_MSAA=1 NHL_RENDER_SCALE=1" "NHL_MSAA=4 NHL_RENDER_SCALE=3 NHL_SYNC_SEED2=11" "NHL_WINDOW=640x480 NHL_RENDER_SCALE=1" "NHL_RENDER_SCALE=2 NHL_SYNC_SEED2=77" "NHL_RENDER_SCALE=2"; do
  i=$((i+1)); LIMIT=${LIMIT:-1500} bash analysis/sync.sh play $n 1 $t$i $v > analysis/sync/$n.$t$i.sum 2>&1 & p="$p $!"; sleep 3; done
wait $p; for k in 1 2 3 4 5; do echo "== copy $k"; grep -v '^---' analysis/sync/$n.$t$k.sum; done
