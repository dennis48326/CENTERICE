# own.py: the whole settings block of both copies, compared (after a match each has its own back)
import sys,subprocess
def get(n):
    c=int(subprocess.run(['py','-3','analysis/net/find.py','analysis/live/%s.pid'%n,'-p','8193C8','4'],capture_output=True,text=True).stdout.split()[0],16)
    return subprocess.run(['py','-3','analysis/net/find.py','analysis/live/%s.pid'%n,'-p','%X'%(c+0x2FC),'1E8' if 0 else '0x1E8'],capture_output=True,text=True).stdout.split()
a,b=get('Ann'),get('Bob'); print(len(a),[('+%X'%(0x2FC+4*i),x,y) for i,(x,y) in enumerate(zip(a,b)) if x!=y])
