# two2.py <first> <second>: two pictures under each other -> analysis/live/two.png
import sys
from PIL import Image
a,b=[Image.open(p) for p in sys.argv[1:3]];o=Image.new('RGB',(1280,960));o.paste(a,(0,0));o.paste(b,(0,480));o.save('analysis/live/two.png')
