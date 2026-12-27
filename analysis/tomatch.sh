# tomatch.sh [extra pad lines..]: start the game and play into a match (about 50 s, needs a saved profile)
cd "$(dirname "$0")/.."; analysis/play.sh start; sleep 6
analysis/play.sh do wait:1500 start wait:3000 start wait:3000 start wait:3000 start wait:3000 start wait:3000 a wait:4000 right wait:1500 a wait:5000 start wait:5000 start wait:4000 a wait:10000 "$@"
