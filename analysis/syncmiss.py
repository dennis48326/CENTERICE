# every wait a playback was too slow for: when the recording's ended, when this copy got there
import re,struct,sys
d=open(sys.argv[1]+'.bin','rb').read(); n=(len(d)-8)//280
ends=[(t,struct.unpack_from('<I',d,8+280*t+36)[0]) for t in range(n)]
s=open(sys.argv[2],errors='replace').read(); arr={}
for t,i in re.findall(r'\] (\d+) wait (\d+): here',s): arr.setdefault(int(i),[]).append(int(t))
for i in range(32):
    e=[t for t,w in ends if w>>i&1]; a=arr.get(i,[])
    if e: print('wait',i,'ended',len(e),'arrived',len(a),'missed',[(t,a[k] if k<len(a) else None) for k,t in enumerate(e) if k>=len(a) or a[k]>t][:12])
