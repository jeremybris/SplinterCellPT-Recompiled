"""Filters and handlers named by the __try scope tables that are not functions of the build yet.
usage: python -P tools/sehfuncs.py <frontend|campaign|versus>"""
import struct,sys,re
from pathlib import Path
w=sys.argv[1]
d=open('assets/'+{'frontend':'default.xbe','campaign':'Offline.xbe','versus':'Online.xbe'}[w],'rb').read()
n,so=struct.unpack_from('<II',d,0x11C);S=[struct.unpack_from('<5I',d,so-0x10000+i*0x38) for i in range(n)]
va=lambda o: next((v+o-r for f,v,vs,r,rs in S if r<=o<r+rs),None)
off=lambda a: next((r+a-v for f,v,vs,r,rs in S if v<=a<v+rs),None)
st=set(int(x,16) for x in re.findall(r'\{0x(\w+)u',Path(f'generated/{w}/x86_func_mapping.cpp').read_text()))
h3=va(d.find(b'VC20XC00'))+8; pro=[]
# _SEH_prolog: push offset _except_handler3; mov eax,fs:[0]; and frames that push the table and the handler themselves
tables={}
k=b'\x68'+struct.pack('<I',h3); i=d.find(k)
while i>=0:
    if d[i-5]==0x68: tables[struct.unpack_from('<I',d,i-4)[0]]=va(i)
    else: pro.append(va(i))
    i=d.find(k,i+1)
for f,v,vs,r,rs in S:
    for o in range(r+5,r+rs-5):
        if d[o]==0xe8 and (v+o-r+5+struct.unpack_from('<i',d,o+1)[0])&0xffffffff in pro and d[o-5]==0x68: tables[struct.unpack_from('<I',d,o-4)[0]]=v+o-r
miss=set(); seen=0; excepts=0
for t,at in tables.items():
    o=off(t); i=0
    while o and i<32:
        prev,flt,hnd=struct.unpack_from('<iII',d,o+i*12)
        if not(-1<=prev<i or prev==-1) or not off(hnd): break
        seen+=1; excepts+=flt!=0
        for x in(flt,hnd):
            if x and x not in st: miss.add((x,at))
        i+=1
print(w,'prolog',[hex(x) for x in pro],len(tables),'tables',seen,'entries',excepts,'with a filter; missing:',[f'{x:X} (from {a:X})' for x,a in sorted(miss)])
