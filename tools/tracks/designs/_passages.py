"""Vaults follow the banked road edges. The entrance and exit
project beyond the walls so the mouth also reads in silhouette."""
import numpy as np
from kit import strut
from kit.paint import rgb

# One half section from the foot of the wall to the keystone. The third
# coordinate is the material on the way to the next point. None is air.
DOCK = [(3310,-920,1), (3820,970,0), (3820,3220,2), (2100,5080,1), (0,5080,None)]
BATHS = [(3380,-980,10), (3380,2150,4), (3130,3490,10), (2340,4590,10),
         (1250,5240,5), (0,5460,None)]
LOGGIA = [(3680,-1180,10), (3680,310,None), (3680,3110,4), (2640,4280,5), (0,4480,None)]
SHED = [(4280,-1010,9), (4280,3920,1), (1480,5510,10), (0,5760,None)]
VIADUCT = [(5380,-2100,None), (5380,3720,10), (3200,3720,1), (2850,4230,10), (0,4230,None)]
CAVE = [(4280,-1690,12), (3540,1160,12), (4120,3550,12), (2210,4890,12), (0,5360,None)]
FURNACE = [(3860,-920,12), (3860,1370,13), (3860,2610,12), (3120,4150,1), (0,4710,None)]
HALL = [(3910,-850,14), (3200,600,15), (3200,2350,14), (2850,3880,14),
        (1980,4850,15), (900,5380,14), (0,5480,None)]
DUCT = [(3310,-1160,1), (4030,1080,None), (4030,3090,15), (2140,3960,1), (0,4000,None)]


def build(s, covers):
    styles = [(DOCK,), (BATHS, LOGGIA), (SHED, VIADUCT), (CAVE, FURNACE), (HALL, DUCT)]
    n = s.t.order
    lamp = rgb(['a2e5ff', 'ffde83', 'ff9a31', 'ff5317', 'ffcf82'][n])
    for number, (start, end) in enumerate(covers):
        shape = styles[n][number]
        sections = list(s.r.span(start, end))
        lines = [sec.back for sec in sections] + [sections[-1].front]
        stone = s.tex([2, 10, 10 if number else 11, 12 if not number else 2, 14][n])
        for side in (-1, 1):
            for i, line in enumerate(lines):
                if i % 5 == 0:
                    m = s.t.model('vault%d' % len(s.t.models))
                rim = []
                for j, (x, y, _) in enumerate(shape):
                    if shape is CAVE:
                        # Independent rock faces meet at one common ridge.
                        y += 630*np.sin(i*.93+j) + 340*np.cos(i*4+side*x)
                        if x:
                            x += 640*np.sin(i*3.7+side*j*2)
                    rim.append(line.mid + side*line.out*x + line.up*y)
                if i:
                    for j, (_, _, mat) in enumerate(shape[:-1]):
                        if mat is None or (shape is DOCK and side == 1 and j == 1 and 2 < i < len(lines)-3):
                            continue
                        if shape is SHED and j == 2 and i % 7 in (1, 2):
                            continue
                        v = .68 + .25*np.cos(j*1.4+i*.28)
                        if mat in (4, 15, 13):
                            v = 1.1
                        if shape is CAVE:
                            v = .5+.31*np.cos(i*2+side*j)
                        m.face([prev[j+1], rim[j+1], rim[j], prev[j]], s.tex(mat),
                               colour=v, both=True, lit=False)
                prev = rim
                portal = i == 0 or i == len(lines)-1
                if portal:
                    # Build a thick return at each opening, including the back
                    # of the parapet visible when looking down from a crest.
                    depth = 1820 if shape is CAVE else 1290
                    inward = lines[1 if not i else -2].mid-line.mid
                    outer = [line.mid + (p-line.mid)*1.36 + line.up*depth*.32 for p in rim]
                    for j in range(len(rim)-1):
                        a, b = outer[j:j+2]
                        m.face([rim[j], rim[j+1], b, a], stone, both=True, lit=False, colour=1.23)
                        m.face([a, b, b+inward, a+inward], stone, both=True)
                        m.face([a+inward, b+inward, rim[j+1]+inward, rim[j]+inward], stone, both=True)
                if shape is CAVE:
                    if i % 5 == (side+1):
                        strut(m, rim[0], rim[1], 240, s.tex(13), lit=False)
                        s.t.light.lamp(rim[1], (1.7,.32,.05), 7020)
                    continue
                if portal or i % (5 if shape is VIADUCT else 4) == 0:
                    width = 940 if portal or shape in (VIADUCT, LOGGIA) else 520
                    # Recess successive courses so their faces do not
                    # sit in the same plane at the spring of the arch.
                    for k,(a,b) in enumerate(zip(rim, rim[1:])):
                        strut(m, a, b, width-55*k, stone, colour=1.52)
                    tip = rim[2 if shape in (LOGGIA, DOCK, HALL) else 1]
                    foot = tip-side*line.out*(width*.53)
                    strut(m, foot-line.up*650, foot+line.up*120, 155, colour=lamp, lit=False)
                    if shape in (SHED, VIADUCT, DUCT):
                        strut(m, rim[0]+line.up*3470, rim[-1]*.55+rim[-2]*.45, 390, stone)
