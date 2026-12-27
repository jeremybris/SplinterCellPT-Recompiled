"""Functions whose code holds a 32-bit value (an address of data): python -P tools/uses.py <frontend|campaign|versus> <hex>..."""
import struct,re,bisect,sys
from pathlib import Path
W=sys.argv[1]; d=open('assets/'+{'frontend':'default.xbe','campaign':'Offline.xbe','versus':'Online.xbe'}[W],'rb').read()
n,so=struct.unpack_from('<II',d,0x11C);S=[struct.unpack_from('<5I',d,so-0x10000+i*0x38) for i in range(n)]
va=lambda o: next((v+o-r for f,v,vs,r,rs in S if r<=o<r+rs),None)
st=sorted(int(x,16) for x in re.findall(r'\{0x(\w+)u',Path(f'generated/{W}/x86_func_mapping.cpp').read_text()))
for x in sys.argv[2:]:
    k=struct.pack('<I',int(x,16)); i=d.find(k)
    while i>=0:
        v=va(i)
        if v: print(x,'at',hex(v),'in',hex(st[bisect.bisect_right(st,v)-1]))
        i=d.find(k,i+1)
