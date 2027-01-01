# steps.sh "<two.sh arguments>" "<..>": two steps, both pictured -> analysis/live/two.png
cd "$(dirname "$0")/../.."; bash analysis/net/two.sh $1; cp analysis/live/shot.png analysis/live/s1.png; bash analysis/net/two.sh $2; py -3 analysis/net/two2.py analysis/live/s1.png analysis/live/shot.png
for n in Ann Bob; do echo == $n; grep -a "NET\]\|LIVE\]\|resolve VA" analysis/live/$n.log | grep -v "ping\|ask\|told" | tail -${T:-4}; done; tail -2 analysis/live/server.log
