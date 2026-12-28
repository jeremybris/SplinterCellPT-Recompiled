"""An input script that begins a campaign map, then walks, looks and plays about in it. usage: roam.py <seconds> <seed>"""
import random, sys
end = float(sys.argv[1]); r = random.Random(sys.argv[2])
for t in (14, 19, 24, 30): print(f'{t} {t + .2} START\n{t + 2} {t + 2.2} B')   # begins the map; B closes the pause menu when that press opened it
t = 33.0
if not sys.argv[2].startswith('1-'):   # other seeds look about in both visions first
    for v in ('LEFT', 'RIGHT'):
        print(f'{t} {t + .2} {v}\n{t + .6} {t + 2.6} LS_UP\n{t + 1} {t + 3.4} RS_{r.choice(["LEFT", "RIGHT"])}\n{t + 3.6} {t + 3.8} {v}')
        t += 4.2
while t < end:
    d = r.uniform(.8, 3)
    print(f'{t:.2f} {t + d:.2f} LS_{r.choice(["UP"] * 5 + ["LEFT", "RIGHT", "DOWN"])}')
    if r.random() < .6: a = t + r.uniform(0, d / 2); print(f'{a:.2f} {a + r.uniform(.2, .9):.2f} RS_{r.choice(["LEFT", "RIGHT"] * 3 + ["UP", "DOWN"])}')
    if r.random() < .8: a = t + r.uniform(0, d); print(f'{a:.2f} {a + .2:.2f} {r.choice(["A", "A", "B", "X", "X", "Y", "RT", "RT", "LT", "LEFT", "RIGHT", "UP", "DOWN", "WHITE", "BLACK", "RTHUMB"])}')
    t += d
