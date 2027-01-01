# go.sh [ENV=..]: both copies fresh, up to the challenge
cd "$(dirname "$0")/../.."; L="bash analysis/live.sh"; $L stop Ann; $L stop Bob; sleep 1; for n in Ann Bob; do $L start $n NHL_NET_CHECK=1 "$@" $([ $n = Bob ] && echo $BOB); done; for n in Ann Bob; do for i in $(seq 40); do grep -aq "signing in" analysis/live/$n.log && break; sleep 1; done; done; sleep 13; bash analysis/liveto.sh menu Ann Bob; sleep 32; bash analysis/liveto.sh match $K; $L shot Ann Bob
for n in Ann Bob; do grep "NET\]" analysis/live/$n.log | grep -v "told\|ask"| tail -3; done
