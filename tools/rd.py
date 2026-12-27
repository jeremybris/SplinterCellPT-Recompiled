"""Dwords of a program's image. usage: rd.py <frontend|campaign|versus> <hex address>:<count> ..."""
import struct,sys
d=open('assets/'+{'frontend':'default.xbe','campaign':'Offline.xbe','versus':'Online.xbe'}[sys.argv[1]],'rb').read()
base,=struct.unpack_from('<I',d,0x104); n,=struct.unpack_from('<I',d,0x11c); sh,=struct.unpack_from('<I',d,0x120)
S=[struct.unpack_from('<5I',d,sh-base+i*56) for i in range(n)]
for a in sys.argv[2:]:
    v,c=a.split(':'); v=int(v,16)
    for f,va,vs,r,rs in S:
        if va<=v<va+rs: print('%06X:'%v,*['%X'%x for x in struct.unpack_from('<%dI'%int(c),d,r+v-va)])
