"""List library entry points that game .text calls (direct call/jmp rel32), with symbol names. argv: section name"""
import struct,re,sys,json,capstone
x=open('game_files/default.xbe','rb').read()
secs={}
S=[('.text',0x11000,0x1000,0x38DE04),('D3D',0x39EE20,0x38F000,0xDF88),('DSOUND',0x3B0680,0x39D000,0x1DF7C),('XNET',0x3CE880,0x3BB000,0x13078),('XONLINE',0x3E1900,0x3CF000,0x2B428),('XGRPH',0x40CD40,0x3FB000,0x264),('XPP',0x428D20,0x41B000,0x90E0),('WMADEC',0x40FAA0,0x401000,0x1927C)]
sym={}
for l in open('analysis/xbsymbols.txt'):
    m=re.match(r'(\w+?)__FUN__\w+?__(.*) = 0x([0-9a-f]+)',l.strip())
    if m: sym[int(m.group(3),16)]=m.group(2)
want=sys.argv[1]; tv,ts=[(s[1],s[1]+s[3]) for s in S if s[0]==want][0]
_,va,off,n=S[0]; t=x[off:off+n]; hits={}
for i in range(len(t)-5):
    if t[i] in(0xE8,0xE9):
        d=(va+i+5+struct.unpack_from('<i',t,i+1)[0])&0xffffffff
        if tv<=d<ts: hits.setdefault(d,[]).append(va+i)
for d in sorted(hits):
    print('%08X'%d,sym.get(d,'?'),len(hits[d]),' '.join('%X'%h for h in hits[d][:6]))
