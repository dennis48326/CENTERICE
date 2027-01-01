"""twin.py nfl|nba <va hex>..: which NHL function is this function of ESPN NFL 2K5 / NBA 2K5, and which of NHL's addresses stand where its own do.
Functions with the same code (addresses masked) first, else the closest ones of about its size. -m: also print the address pairs."""
import json,struct,sys,capstone,re,collections,difflib,pickle,os
Q='Q:/Claude/'; GAMES={'nfl':Q+'2K','nba':Q+'NBA2K5','nhl':Q+'2KHOCKEY'}
md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32)
iv=lambda v:int(v,16) if isinstance(v,str) else v
HEX=re.compile('0x[0-9a-f]+')
class G:
    def __init__(s,k):
        p=GAMES[k]; x=s.x=open(p+'/game_files/default.xbe','rb').read(); n,sh=struct.unpack_from('<II',x,0x11c)
        s.S=[struct.unpack_from('<5I',x,sh-0x10000+i*56) for i in range(n)]
        s.F={iv(f['start']):iv(f['end']) for f in json.load(open(p+'/xboxrecomp/tools/disasm/output/functions.json'))}
    def off(s,v):
        for f,a,vs,r,rs in s.S:
            if a<=v<a+rs: return r+v-a
    def code(s,a):
        """[(masked text, [addresses])]"""
        o=s.off(a); e=s.F.get(a,a+0x200); out=[]
        if o is None: return out
        for i in md.disasm(s.x[o:o+e-a],a):
            ad=[]
            def m(t):
                v=int(t[0],16)
                if i.mnemonic[0]=='j' and a<=v<e: return '+%x'%0
                if 0x10000<=v<0x2000000: ad.append(v); return '@'
                return t[0]
            out.append((i.mnemonic+' '+HEX.sub(m,i.op_str),ad))
        return out
def index(k):
    c=Q+'2KHOCKEY/analysis/net/%s.pkl'%k
    if os.path.exists(c): return pickle.load(open(c,'rb'))
    g=G(k); d={a:g.code(a) for a in g.F if a<0x600000 and g.F[a]-a<0x6000}
    pickle.dump(d,open(c,'wb')); return d
if __name__=='__main__':
    a=sys.argv[1:]; more='-m' in a; a=[q for q in a if q!='-m']
    A=index(a[0]); B=index('nhl'); key=lambda c:tuple(t for t,_ in c)
    same=collections.defaultdict(list)
    for v,c in B.items(): same[key(c)].append(v)
    for h in a[1:]:
        v=int(h,16)
        if v not in A: print('%X: no function'%v); continue
        k=key(A[v]); got=[(1.0,b) for b in same.get(k,[])][:6]
        if not got:
            bag=collections.Counter(k); cand=[]
            for b,c in B.items():
                if not .5*len(k)<=len(c)<=2*len(k): continue
                o=sum((bag&collections.Counter(t for t,_ in c)).values())*2/(len(k)+len(c)); cand.append((o,b))
            cand.sort(reverse=True)
            got=sorted(((difflib.SequenceMatcher(None,k,key(B[b]),False).ratio(),b) for o,b in cand[:25]),reverse=True)[:3]
        print('%X (%d) -> %s'%(v,len(k),'  '.join('%X %.2f'%(b,r) for r,b in got)))
        if more and got:
            b=got[0][1]; sm=difflib.SequenceMatcher(None,k,key(B[b]),False); pairs=[]
            for i,j,n in sm.get_matching_blocks():
                for q in range(n):
                    for p in zip(A[v][i+q][1],B[b][j+q][1]):
                        if p not in pairs: pairs.append(p)
            print('   '+' '.join('%X=%X'%p for p in pairs))
