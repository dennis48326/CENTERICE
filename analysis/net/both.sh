# both.sh: live/s1.png over live/s2.png as live/two.png
cd "$(dirname "$0")/../live"; py -3 -c "
from PIL import Image
a=[Image.open('s%d.png'%i) for i in (1,2)]; o=Image.new('RGB',(1280,960)); [o.paste(x,(0,480*i)) for i,x in enumerate(a)]; o.save('two.png')"
