import subprocess,sys,time
def peek(n,a,k):
    o=subprocess.run(['py','-3','analysis/net/find.py','analysis/live/%s.pid'%n,'-p','%x'%a,hex(k)],capture_output=True,text=True).stdout; return [int(x,16) for x in o.split()]
for n in('Ann','Bob'):
    print(n,'869090:',['%X'%x for x in peek(n,0x869090,0x18)],'86BEC0',['%X'%x for x in peek(n,0x86BEC0,0x14)])
    d=peek(n,0x86BED4,0x244*16)
    for i in range(16):
        p=d[i*0x91:(i+1)*0x91]; print(i,['%X'%x for x in p[0x54:0x60]],' '.join('%X'%p[0x79+2*k] for k in range(12)),' all nonzero',sum(1 for x in p if x))
