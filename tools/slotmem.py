"""Guest memory of a test slot's last capture, for import: M(slot).u32(address), .f32, .find(bytes)"""
import struct, glob
class M:
    def __init__(s, slot):
        d = [x for x in sorted(glob.glob(f'out/sweep/{slot}/capture/*/')) if glob.glob(x + 'memory.bin')][-1]
        s.b = open(d + 'memory.bin', 'rb').read()
        s.r = [tuple(int(x, 16) for x in l.split()) for l in open(d + 'memory.txt').read().splitlines()[1:] if l.strip()]
    def raw(s, a, n):
        for v, k, o in s.r:
            if v <= a < v + k: return s.b[o + a - v:o + a - v + min(n, v + k - a)].ljust(n, b'\0')
        return bytes(n)
    def u32(s, a): return struct.unpack('<I', s.raw(a, 4))[0]
    def f32(s, a): return struct.unpack('<f', s.raw(a, 4))[0]
    def find(s, p, most=50):
        out, i = [], s.b.find(p)
        while i >= 0 and len(out) < most:
            out += [v + i - o for v, k, o in s.r if o <= i < o + k]
            i = s.b.find(p, i + 1)
        return out
