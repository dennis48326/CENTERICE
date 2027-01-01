# snap.py <who> <out>: the game's data (0x4D0000..0x9F8000) to a file | snap.py -d <a> <b> [<c>]: dwords that differ between a and b (and same in b, c)
import sys,subprocess,ctypes
if sys.argv[1]=='-d':
    a,b=[open(x,'rb').read() for x in sys.argv[2:4]]; c=open(sys.argv[4],'rb').read() if len(sys.argv)>4 else None
    for i in range(0,len(a)-3,4):
        if a[i:i+4]!=b[i:i+4] and (c is None or c[i:i+4]==a[i:i+4]): print('%X %08X %08X'%(0x4D0000+i,int.from_bytes(a[i:i+4],'little'),int.from_bytes(b[i:i+4],'little')))
else:
    o=subprocess.run(['py','-3','analysis/net/find.py','analysis/live/%s.pid'%sys.argv[1],'-p','4D0000','0x528000'],capture_output=True,text=True).stdout.split()
    open(sys.argv[2],'wb').write(b''.join(int(x,16).to_bytes(4,'little') for x in o))
