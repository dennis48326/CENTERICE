#!/bin/bash
# shots.sh: convert the live session's new pictures and make the sheet from those with number >= $1
cd "$(dirname "$0")/.."; python - $1 <<'P'
import glob,re,os,sys
from PIL import Image
for f in glob.glob('analysis/shots/p-*.bmp'):
    Image.open(f).convert('RGB').save(f[:-3]+'png'); os.remove(f)
for f in glob.glob('analysis/shots/p-*.png'):
    if int(re.search(r'-(\d+)\.png',f)[1])<int(sys.argv[1]): os.remove(f)
P
${PY:-python} analysis/sheet.py p; analysis/play.sh alive; grep "ICALL\|CRASH\|not handled" analysis/play.log | cut -c1-200 | tail -${2:-6}
