# obj.py <who> <vtable hex> <dwords>: where an object with this table lies, and its dwords
import sys
n,vt,c=sys.argv[1],int(sys.argv[2],16),int(sys.argv[3]); sys.argv=['find.py','analysis/live/%s.pid'%n,'-p','8193C8','4']; exec(open('analysis/net/find.py').read())
for a in range(0x10000,0x4000000,0x10000):
    d=rd(a,0x10000); i=-1
    while 1:
        i=d.find(struct.pack('<I',vt),i+1)
        if i<0: break
        if i%4==0:
            v=struct.unpack('<%dI'%c,rd(a+i,4*c)); print('%X'%(a+i)); [print('  +%X'%(k*4),' '.join('%X'%x for x in v[k:k+8])) for k in range(0,c,8)]
