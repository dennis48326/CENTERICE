"""imm.py <hex imm>..: instructions of the game code that use this constant or displacement"""
import json,struct,sys,capstone,re
x=open('game_files/default.xbe','rb').read(); iv=lambda v:int(v,16) if isinstance(v,str) else v
md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32); W=['0x'+a.lower() for a in sys.argv[1:]]
for f in json.load(open('xboxrecomp/tools/disasm/output/functions.json')):
    a,b=iv(f['start']),iv(f['end'])
    if a>0x39EE00: continue
    for i in md.disasm_lite(x[a-0x10000:b-0x10000],a):
        if any(w in re.findall('0x[0-9a-f]+',i[3]) for w in W): print('%X in %s: %s %s'%(i[0],f['name'],i[2],i[3]))
