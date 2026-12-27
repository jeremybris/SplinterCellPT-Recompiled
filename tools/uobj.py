"""Unreal objects in a Versus test slot's last capture, for import: names, O(slot).instances(class name)"""
import struct, sys
sys.path.insert(0, 'tools')
from slotmem import M
HASH = 0x3806A8  # FName's hash table, 4096 chains
class O(M):
    def __init__(s, slot):
        super().__init__(slot)
        s.names, s.ids = {}, {}
        for i in range(4096):
            e, n = s.u32(HASH + 4 * i), 0
            while e and n < 500:
                raw = s.raw(e, 160); idx = struct.unpack_from('<I', raw)[0]
                s.names[idx] = (e, raw); e = s.next(raw); n += 1
        for i, (e, raw) in s.names.items():
            t = raw[12:].decode('utf-16le', 'replace').split('\0')[0]; s.names[i] = t; s.ids[t.lower()] = i
    def name(s, a): return s.names.get(s.u32(a + 0x20), '?')
    def named(s, n):  # objects of that name: their name at +20 and a class at +24 which is an object itself
        i = s.ids[n.lower()]; return [a - 0x20 for a in s.find(struct.pack('<I', i), 400) if s.u32(s.u32(a + 4) + 0x24) in (s.u32(a + 4), s.u32(s.u32(a + 4) + 0x24)) and s.name(s.u32(a + 4)) != '?']
    def cls(s, a): return s.name(s.u32(a + 0x24))
    def instances(s, c): return [a - 0x24 for k in s.named(c) if s.cls(k) == 'Class' for a in s.find(struct.pack('<I', k), 400) if s.name(a - 0x24) != '?']
    def next(s, raw): return struct.unpack_from('<I', raw, 8)[0]
