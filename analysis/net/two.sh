# two.sh [wait:]<who>=<keys,comma> ... : keys to copies, then a picture of both in live/shot.png. A number = seconds to wait
cd "$(dirname "$0")/../.."; for a in "$@"; do case $a in [0-9]*) sleep $a;; *) bash analysis/live.sh say ${a%%=*} $(echo "${a#*=}" | tr , ' ');; esac; done; bash analysis/live.sh shot Ann Bob
