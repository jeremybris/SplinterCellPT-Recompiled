# strings of a program matching a pattern, with the code that refers to them. usage: strs.py <frontend|campaign|versus> <regex>
import re,struct,sys
d=open('assets/'+{'frontend':'default.xbe','campaign':'Offline.xbe','versus':'Online.xbe'}[sys.argv[1]],'rb').read()
base,=struct.unpack_from('<I',d,0x104); n,=struct.unpack_from('<I',d,0x11c); sh,=struct.unpack_from('<I',d,0x120)
S=[struct.unpack_from('<5I',d,sh-base+i*56) for i in range(n)]
def va(o):
    for f,v,vs,r,rs in S:
        if r<=o<r+rs: return v+o-r
def show(v,s):
    refs=[hex(va(x.start()) or 0) for x in re.finditer(re.escape(struct.pack('<I',v)),d)]
    print(hex(v),s[:110],refs[:8])
rx=re.compile(sys.argv[2],re.I)
for m in re.finditer(rb'[\x20-\x7e]{3,}',d):
    s=m[0].decode()
    if rx.search(s) and va(m.start()) is not None: show(va(m.start()),s)
for m in re.finditer(rb'(?:[\x20-\x7e]\0){3,}',d):
    s=m[0].decode('utf-16le')
    if rx.search(s) and va(m.start()) is not None: show(va(m.start()),'L'+s)
