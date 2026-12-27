"""phases.py <log>..: the GPU thread's time per 1000 batches, by phase (frames after 2600 with over 800 batches)."""
import re,sys
import numpy as np
for f in sys.argv[1:]:
    r=[tuple(map(float,m)) for m in re.findall(r'\[GPUF\] (\d+) span ([\d.]+) .*?batches (\d+) verts (\d+) tris \d+ \| xf ([\d.]+) asm ([\d.]+) be ([\d.]+) \(first [\d.]+ small ([\d.]+) dedup ([\d.]+)',open(f,errors='replace').read())]
    a=np.array([x for x in r if x[0]>2600 and x[2]>800]); n=a[:,2:3]/1000
    print(f,len(a),'batches %.0f verts %.0f'%tuple(np.median(a[:,2:4],0)),'| ms/1000 batches: span %.2f xf %.2f asm %.2f be %.2f small %.2f dedup %.2f'%tuple(np.median(a[:,[1,4,5,6,7,8]]/n,0)))
