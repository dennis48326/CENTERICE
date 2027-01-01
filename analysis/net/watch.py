# watch.py <who> <va hex> <dwords> <seconds> [keys..]: every change of these dwords, while the keys are given
import sys,time,subprocess
n,a,c,s=sys.argv[1],int(sys.argv[2],16),int(sys.argv[3]),float(sys.argv[4]); keys=sys.argv[5:]
sys.argv=['find.py','analysis/live/%s.pid'%n,'-p','8193C8','4']; exec(open('analysis/net/find.py').read())
if keys: subprocess.run(['bash','analysis/live.sh','say',n]+keys)
t=time.time(); old=None
while time.time()-t<s:
    v=struct.unpack('<%dI'%c,rd(a,c*4))
    if v!=old: print('%.3f'%(time.time()-t),' '.join('%X'%x for x in v)); old=v
