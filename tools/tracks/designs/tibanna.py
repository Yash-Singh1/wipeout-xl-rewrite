"""Tibanna. Leave the upper concourse and follow the gas line down
through the compressor. The return leg runs below the city."""
import numpy as np
from kit import V, strut
from kit.paint import rgb
from ._race import Stage


def make():
    s = Stage(4)
    t = s.t
    shell, windows, iron = s.tex(14), s.tex(15), s.tex(1)
    gold = rgb('ffd181')
    s.deck(windows, 870)

    # Signal the broad repair lane on the approach to the grid.
    pit = s.sign('PIT', '9f1f14', 'fff3da')
    m = s.model(.21)
    m.box(-3350, -2980, -940, 4250, -230, 220, shell)
    m.box(-3300, -130, 3280, 4270, -140, 140, iron)
    m.face([(-3210,4170,-165), (-220,4170,-165), (-220,3380,-165), (-3210,3380,-165)], pit, lit=False)
    for at in s.row(.23, .75, 3300):
        m = s.model(at, -2950)
        m.box(-120, 120, -430, 610, -180, 180, iron, sides='lrfbu')
        m.box(-150, 150, 610, 1170, -210, 210, colour=(1,.17,.08), lit=False)
    # The inhabited decks taper to a needle far beneath the promenades.
    # In the lower district the ship looks up at their shadowed bellies.
    for a, b, side, high in [(35, 2, 1, -2200), (1.4, 3.4, -1, -1800), (5.2, 7.6, 1, -1200),
                              (7.7, 10, -1, -6200), (22.53, 23.3, -1, 6400), (25, 28.4, 1, 5610),
                              (27.7, 29, -1, -4210), (30, 32, 1, 2200), (32.2, 35.6, -1, -1820)]:
        for j, at in enumerate(s.row(a, b, 18300)):
            scale = [1, .65, 1.45][j % 3]
            m = s.model(at, side*(9400*scale+5400), high+1850*np.sin(j*5), 8630*scale)
            if not m:
                continue
            p = m.place
            m.move(p, scale=scale)
            m.lathe([(90, -13900), (700, -6500), (2850, -4870), (6120, -2990),
                     (8250, -1180), (8310, -810), (7500, -330), (5800, 0), (0, 60)], 12,
                    [iron, shell, windows, shell, windows, shell, windows, shell], around=6)
            towers = [(0, 0, 11300), (2440, 2060, 6400), (-3340, 430, 3500), (590, -3600, 4750)]
            for dx, dz, h in towers[:1+int(at*7)%4]:
                m.move(p+scale*V(dx, 0, dz), scale=(scale, scale*h/8000, scale))
                m.lathe([(1440, 0), (1440, 960), (960, 1600), (810, 6020),
                         (925, 6350), (880, 7200), (245, 7810), (0, 10500)], 6,
                        [windows, shell, shell, shell, windows, shell, shell], around=3)
    # Two sets of transfer galleries, first high among the apartments,
    # later at the mouth of the low-level pressure line.
    for a, b, side in [(35.8, 1.22, 1), (2.9, 3.49, -1), (5.52, 6.8, -1),
                       (22.4, 23.5, 1), (25.2, 25.9, -1), (30.85, 32, -1), (33.1, 34.4, 1)]:
        for j, at in enumerate(s.row(a, b, 5860)):
            m = s.model(at, side*4720, radius=1980)
            if not m:
                continue
            m.lathe([(460, -8200), (1650, -1340), (1830, 220), (1540, 4700), (1980, 5100),
                     (1600, 6770), (0, 7880)], 8, [iron, shell, windows, shell, windows, shell], around=4)
            if j % 3 == 0:
                m.tube([(0, 5560, 0), (-side*9250, 5560, 0)], 1270, 8, shell, around=4, ends=True)
                m.box(-side*4600-2800, -side*4600+2800, 4170, 4420, -320, 320, colour=gold, lit=False)
                s.shade(at, .51, 2)

    # The central shaft is concentric with the 450 degree helix. Each bank
    # of moving vanes is a separate rigid assembly about the same axis.
    centre = V(128000*.74, 0, 152000*.74)
    shaft = t.model('compressor').move(centre)
    shaft.lathe([(5400, -29000), (10700, -16500), (9400, -13200), (7340, -11800),
                 (7340, 11700), (10200, 13800), (11700, 15800), (9400, 17800),
                 (4500, 21000), (1650, 27500)], 24,
                [windows, shell, iron, windows, iron, shell, windows, shell, windows], around=12)
    for j, y in enumerate((-9900, -3400, 3100, 9600)):
        pivot = centre+V(0, y, 0)
        rim = t.model('rim%d' % j).move(pivot)
        rim.lathe([(7340, -2480), (9330, -2080), (9330, -1590)], 24, shell, around=12)
        rim.lathe([(9330,-1590), (9330,-1280), (7340,-1190)], 24, colour=[gold, (.32,.24,.2)], lit=False)
        rotor = t.model('rotor%d' % j, pivot=pivot)
        for a in range(0, 360, 15):
            rotor.move(pivot, a)
            strut(rotor, (-780, -620, 8190), (0, 3360, 9900), 1050, shell)
        t.motion.spin(rotor, 'y', 540 if j % 2 else 790)
    for i, at in enumerate(s.row(10.8, 20.26, 8350)):
        m = s.model(at)
        m.tube([(0, -1820, 0), (-3450, -1430, 0), (-3690, 1900, 0),
                (-2540, 4250, 0), (7960, 4290, 0)], 590, 8, shell, around=4)
        m.box(-3370, -2900, 480, 2340, -240, 240, colour=gold, lit=False)
        t.light.lamp(m.to((-2500, 2120, 0)), (2.2, .92, .26), 6380)
        if .24 < (at-10.8)/9.46 < .54 or i in (0, 2):
            # See the outer lip in chase view even with the camera
            # looking tangentially past the central shaft.
            m.box(-6290, -4800, -5200, 8900, -1830, 1830, windows, tile=4380)
            m.box(-5480, 9100, 4670, 6180, -1540, 1540, iron, tile=3150)
            m.box(-5080, 2370, 4710, 5130, -1580, -1550, colour=gold, lit=False)
            strut(m, (-5300, -1170, 0), (-3300, 4100, 0), 1260, shell)
        s.shade(at, .43, 2)
    # Fork around the feed pipes. The second line drops under the ducts.
    for at in s.row(29.435, 29.62, 3400):
        m = s.model(at, -3380)
        m.tube([(0, -14100, 0), (0, 2520, 0), (-860, 3520, 0), (-8810, 3520, 0)],
               810, 8, windows, around=4, ends=True)
        m.lathe([(1080, -900), (1080, 700)], 8, shell, around=4)
    # A few refinery tugs make the depth of the open approaches legible.
    for i, at in enumerate([7.57, 7.57, 27.36]):
        m = s.model(at, 0, 5330+i*1260, moving=True)
        m.move(m.place)
        m.tube([(0, 0, -1940), (0, 0, 310), (0, 0, 2180)], [490, 740, 130], 6, shell, ends=True)
        m.box(-2180, 2180, -200, 150, -610, 310, windows)
        for x in (-1910, 1910):
            m.tube([(x, 0, -1820), (x, 0, 540), (x, 0, 960)], [400, 380, 160], 6, windows, ends=True)
        m.name = 'GasTug%d' % (i+1)
        s.circle(m, 15400 + 3800*i, 512, phase=i*24, bank=7)
    # As the road unwinds from the shaft, a collector coasts overhead.
    # Slung tanks, lifting cells and a row of hot intakes on the belly.
    barge = s.model(21.77, up=10450, moving=True)
    barge.name = 'CloudHarvester'
    barge.tube([(-14600,0,0),(-10400,0,0),(7000,0,0),(11900,1800,0)],
               [1120,2700,3110,760], 8, shell, ends=True, around=4)
    for z in (-4310,4310):
        barge.tube([(-10700,2170,z),(-7860,2170,z),(7040,2170,z),(9900,2170,z)],
                   [480,2340,2340,430],8,windows,ends=True,around=4)
        for x in (-6100,4900):
            strut(barge,(x,0,0),(x,2170,z),1370 if z>0 else 1200,iron)
    for x in range(-8300,8100,2900):
        barge.tube([(x,-2100,0),(x,-4220,0),(x,-4470,0)], [1030,1270,780], 8,iron,ends=True)
        barge.tube([(x,-4500,0),(x,-4640,0)], 730, 8, colour=gold,lit=False,ends=True)
    t.motion.keys(barge,[(0,barge.to((-32000,6400,2500))), (42,barge.to((-4600,-2190,0))),
                         (78,barge.to((12700,-1430,0))), (172,barge.to((74000,24650,8000)))],
                  trigger=20.41)
    t.opening_view = (98, 146, 8400)
    return t
