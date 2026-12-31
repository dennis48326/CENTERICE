"""dumpw.py <va> <words> [per row]: data words of the xbe, strings and functions shown"""
import struct,sys,json
x=open('game_files/default.xbe','rb').read(); n,sh=struct.unpack_from('<II',x,0x11c)
S=[struct.unpack_from('<5I',x,sh-0x10000+i*56) for i in range(n)]
def off(v):
    for f,a,vs,r,rs in S:
        if a<=v<a+rs: return r+v-a
def st(v):
    o=off(v)
    if o is None or v<0x11000: return
    e=x.find(b'\0',o); s=x[o:e]
    if 2<=len(s)<60 and all(32<=c<127 for c in s): return repr(s.decode())
a=int(sys.argv[1],16); c=int(sys.argv[2],0); p=int(sys.argv[3]) if len(sys.argv)>3 else 4
for i in range(0,c,p):
    w=struct.unpack_from('<%dI'%p,x,off(a+i*4)); print('%X:'%(a+i*4),' '.join(st(v) or '%X'%v for v in w))
