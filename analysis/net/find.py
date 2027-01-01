"""find.py <pid file> <text>: where this UTF-16 text lies in the game's memory; peek.py style: find.py <pid file> -p <va hex> <bytes>"""
import ctypes,sys
from ctypes import wintypes as w
k=ctypes.windll.kernel32; k.OpenProcess.restype=w.HANDLE
class M(ctypes.Structure): _fields_=[('b',ctypes.c_ulonglong),('ab',ctypes.c_ulonglong),('ap',w.DWORD),('p',w.DWORD),('s',ctypes.c_ulonglong),('st',w.DWORD),('pr',w.DWORD),('t',w.DWORD),('p2',w.DWORD)]
pid=int(open(sys.argv[1]).read())
import subprocess
# bash pid -> windows pid
pid=int([l.split() for l in subprocess.run(['ps','-p',str(pid)],capture_output=True,text=True).stdout.splitlines()][-1][3])
h=k.OpenProcess(0x410,False,pid)
import re
m=re.search(r'Offset: 0x([0-9A-Fa-f]+)',open(sys.argv[1].replace('.pid','.log'),errors='ignore').read()); OFF=int(m[1],16) if m else 0
def rd(a,n):
    a+=OFF
    b=ctypes.create_string_buffer(n); g=ctypes.c_size_t(); k.ReadProcessMemory(h,ctypes.c_void_p(a),b,ctypes.c_size_t(n),ctypes.byref(g)); return b.raw[:g.value]
if sys.argv[2]=='-p':
    d=rd(int(sys.argv[3],16),int(sys.argv[4],0)); import struct
    print(' '.join('%08X'%v for v in struct.unpack('<%dI'%(len(d)//4),d[:len(d)//4*4])))
else:
    for a in range(0x10000,0x4000000,0x10000):
        d=rd(a,0x10200); i=d.find(sys.argv[2].encode('utf-16-le'))
        if 0<=i<0x10000: print('%X'%(a+i))
