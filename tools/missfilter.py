"""The likely functions in missingfuncs.py's list. usage: missfilter.py <frontend|campaign|versus>
Kept: the address follows a return, a jump or padding, decodes to a return or jump, and opens as compiled code does."""
import struct,re,sys,capstone
W=sys.argv[1]; d=open('assets/'+{'frontend':'default.xbe','campaign':'Offline.xbe','versus':'Online.xbe'}[W],'rb').read()
n,so=struct.unpack_from('<II',d,0x11C); S=[struct.unpack_from('<5I',d,so-0x10000+i*0x38) for i in range(n)]
off=lambda v: next((r+v-va for f,va,vs,r,rs in S if va<=v<va+rs),None)
md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32)
bad={'in','out','insb','insd','outsb','outsd','les','lds','arpl','bound','into','retf','iretd','aaa','aas','daa','das','aam','aad','hlt','salc','enter','cli','sti','fsubr','sahf','lahf','xlatb','popal','pushal','loop','loope','loopne','jecxz','int','icebp'}
for l in open('analysis/miss-%s.txt'%W):
    v=int(l.split()[0],16); o=off(v)
    p=d[o-8:o]
    if not(p[-1] in(0xCC,0x90,0xC3) or p[-3]==0xC2 and p[-1]==0 or p[-5]==0xE9 or p[-2]==0xEB or p[-5]==0xE8): continue
    ins=[]; ok=False
    for i in md.disasm(d[o:o+0x600],v):
        ins.append(i)
        if i.mnemonic in bad or (i.op_str.startswith('byte ptr [eax], al')): break
        if i.mnemonic in('ret','jmp'): ok=True; break
    if ok and ins[0].mnemonic not in('add','adc','sbb') : print(l.rstrip()[:200])
