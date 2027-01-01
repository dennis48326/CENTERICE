#!/bin/bash
# liveto.sh menu <who>..: from the start to Xbox Live's menu (each copy once has to save a profile: live.sh start, A at SAVE PROFILE)
# liveto.sh create <who> [keys on the create screen..]: opens a match | opti <who>: finds it | challenge <who> | accept <who>
# liveto.sh match [keys..]: all of it with Ann (opens) and Bob (challenges), both in Xbox Live's menu, up to the choice of teams
cd "$(dirname "$0")/.."; L="bash analysis/live.sh"; T="bash analysis/liveto.sh"; c=$1; shift
D5="down wait:250 down wait:250 down wait:250 down wait:250 down wait:250 down wait:400"
case $c in
menu) for n in "$@"; do $L say $n start wait:3000 start wait:3000 start wait:3500 b wait:2500 b wait:2500 $D5 a wait:2500 down wait:300 a wait:7000; done;;
create) n=$1; shift; $L say $n down wait:400 down wait:400 a wait:3000 "$@" start wait:5000;;
opti) $L say $1 down wait:400 a wait:3000 start wait:5000;;
challenge) $L say $1 a wait:1500 down wait:400 a wait:3000;;
match) $T create Ann "$@"; sleep 14; $T opti Bob; sleep 12; $T challenge Bob; sleep 6;;
play) # from the challenge to the ice: Ann (Colorado) at Bob (Columbus); RA, RB: their random buttons
 w() { for i in $(seq ${2:-60}); do grep -aq "$1" analysis/live/Ann.log && return; sleep 1; done; echo "no: $1"; }
 $L say Ann y wait:1200 a wait:1500 a wait:500; w "exchanging pads"; sleep $((14+${SLOW:-0}))
 # ranked (K set): the host is always the home team, on the right
 H=left; G=right; [ -n "$K" ] && { H=right; G=left; }
 $L say Ann $H wait:800 rt wait:600; $L say Bob $G wait:800 rt wait:500 rt wait:600; sleep $((4+${SLOW:-0}/2))
 $L say Ann a wait:500; $L say Bob a wait:500; sleep $((5+${SLOW:-0}/2)); $L say Ann a wait:500; sleep $((4+${SLOW:-0}/2)); $L say Bob a wait:500; sleep $((5+${SLOW:-0}/2))
 $L say Ann down wait:500 a wait:500; sleep $((4+${SLOW:-0}/2)); $L say Bob down wait:500 a wait:500; w "a match there 1"; grep -aq "a match there 1" analysis/live/Ann.log || exit 1; sleep 8
 $L say Ann random:${RA:-11}; $L say Bob random:${RB:-7};;
esac
