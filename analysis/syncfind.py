"""syncfind.py <dump>: the puck and the skaters in a dump of the sync test (NHL_SYNC_DUMP)"""
import numpy as np,sys
A=np.fromfile(sys.argv[1],'<u4'); f=A.view('<f4'); M=0x3FFFFFF; X=lambda a:((a&M)+(0x4000000 if a>>31 else 0))//4
R=lambda a:int(A[X(a)]); F=lambda a,n:f[X(a):X(a)+n]
print('puck',hex(R(0x8194D4)),'at',F(R(R(0x8194D4)+0x18A4),3))
for g in (0x8194E0,0x8194DC):
    t=R(g); print('team',hex(t))
    for i in range(26):
        p=R(t+0x1C+4*i)
        if p>=0x80000000: print('  %2d %X vt %X pos@%X %s'%(i,p,R(p),R(p+0x18A4),F(R(p+0x18A4),3)))
