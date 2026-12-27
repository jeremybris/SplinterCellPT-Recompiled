"""The C++ exceptions and return addresses on a captured guest stack.
usage: python -P tools/thrown.py <frontend|campaign|versus> <capture folder> <esp hex> [bytes]"""
import struct,sys,re,bisect
from pathlib import Path
W,D,esp=sys.argv[1],sys.argv[2].rstrip('/')+'/',int(sys.argv[3],16); N=int(sys.argv[4],0) if len(sys.argv)>4 else 0xC00
b=open(D+'memory.bin','rb').read()
R=[tuple(int(x,16) for x in l.split()) for l in open(D+'memory.txt').read().splitlines()[1:] if l.strip()]
x=open('assets/'+{'frontend':'default.xbe','campaign':'Offline.xbe','versus':'Online.xbe'}[W],'rb').read()
n,so=struct.unpack_from('<II',x,0x11C);S=[struct.unpack_from('<5I',x,so-0x10000+i*0x38) for i in range(n)]
def rd(a,k):
    for s,z,o in R:
        if s<=a<s+z: return b[o+a-s:o+a-s+min(k,s+z-a)].ljust(k,b'\0')
    for f,v,vs,r,rs in S:
        if v<=a<v+rs: return x[r+a-v:r+a-v+k].ljust(k,b'\0')
    return bytes(k)
u=lambda a: struct.unpack('<I',rd(a,4))[0]
st=sorted(int(q,16) for q in re.findall(r'\{0x(\w+)u',Path(f'generated/{W}/x86_func_mapping.cpp').read_text()))
hi=st[-1]+0x1000
for a in range(esp,esp+N,4):
    v=u(a)
    if v==0xE06D7363 and u(a+16)>=3 and u(a+20)>>4==0x1993052:
        t=u(a+28); arr=u(t+12); names=[rd(u(u(arr+4+4*i)+4)+8,60).split(b'\0')[0].decode('latin1') for i in range(min(u(arr),8))]
        o=u(a+24); print(f'{a:08X} THROWN {names} object {o:08X}: {rd(o,64)!r} -> {rd(u(o),80)!r}')
    if st[0]<=v<hi and (rd(v-5,1)==b'\xe8' or rd(v-2,1)==b'\xff' or rd(v-3,1)==b'\xff' or rd(v-6,1)==b'\xff'):
        t=(v+struct.unpack('<i',rd(v-4,4))[0])&0xffffffff if rd(v-5,1)==b'\xe8' else 0
        print(f'{a:08X} ret {v:06X} in {st[bisect.bisect_right(st,v)-1]:06X} call {t:06X}')
