"""Build the seven miniature scenery models for the 1995 menu.

Coordinates are in the disc menu's local space, Y up. Only scenery is
stored here. The port fits the player's road through it at load time.
Run python3 -B tools/tracks/landmarks.py after changing the compositions.
"""
from pathlib import Path

from kit import Light, Model, strut
from kit.mesh import write
from kit.paint import rgb

iron, silver, copper, brass = map(rgb, ('454569', '98afbe', 'b64329', 'd89336'))


def ridge(m, position, scale, heading, stone, crest):
    """An asymmetric escarpment with a saddle and two summits."""
    m.move(position, heading, scale)
    rim = [(-1, 0, -.3), (-.54, 0, -1), (.34, 0, -.75), (1, 0, -.24),
           (.84, 0, .58), (.14, 0, 1), (-.78, 0, .68)]
    a, b, c = (-.51, .68, .05), (-.15, .4, .24), (.28, 1, -.16)
    for i, peak in enumerate((a, c, c, c, c, b, a)):
        m.face([rim[(i+1) % 7], rim[i], peak], colour=stone, both=True)
    for triangle in [(rim[1], a, c), (rim[5], c, b), (rim[6], b, a), (a, b, c)]:
        m.face(triangle, colour=crest, both=True)


def firs(m, points):
    for x, y, z, h in points:
        m.move((x, y, z), 22, h)
        m.lathe([(.08, 0), (.08, .35), (.32, .35), (0, 1)], 4,
                colour=[rgb('64351d'), rgb('184530'), rgb('348657')])


def altima(m):
    # The Canadian valley. A vermilion suspension bridge spans the
    # long low diagonal, with the return leg climbing past the pines.
    rock, snow = rgb('437569'), rgb('a2bdb6')
    ridge(m, (-112, -218, -351), (228, 274, 140), -9, rock, snow)
    ridge(m, (164, -218, -388), (151, 211, 139), 24, rock, snow)
    ridge(m, (-185, -153, 341), (174, 225, 144), -48, rock, rgb('6a977d'))
    firs(m, [(-340, -120, -265, 95), (-305, -120, -312, 135), (-253, -120, -239, 84),
             (32, -129, 301, 157), (11, -129, 406, 103), (-61, -129, 435, 134)])
    m.move((-110, -140, 3), 116)
    for z in (-87, 87):
        for x in (-56, 56):
            m.box(x-11, x+11, -71, 160, z-13, z+13, colour=copper)
            for end in (0, 2*z):
                strut(m, (x, 148, z), (x, 24, end), 7, colour=brass)
        m.box(-55, 55, 106, 128, z-11, z+11, colour=copper)


def karbonis(m):
    # A tiered shrine between the straights, with two torii on the
    # eastern run. Low evergreen hills leave the jumps unobstructed.
    ridge(m, (-21, -114, 393), (118, 206, 180), -22, rgb('22625a'), rgb('5b9682'))
    ridge(m, (-47, -110, -480), (121, 162, 115), 23, rgb('22625a'), rgb('5b9682'))
    m.move((-8, -100, -118), 22)
    for i, r in enumerate((115, 94, 71)):
        y = 79*i
        m.box(-r*.56, r*.56, y, y+55, -r*.56, r*.56, colour=copper)
        m.box(-r, r, y+55, y+93, -r, r, colour=rgb('4c8a90'), taper=.36)
    m.lathe([(19, 245), (13, 292), (0, 363)], 5, colour=brass)
    for x0, z in ((199, 92), (190, 200)):
        m.move((x0, -60, z))
        for x in (-61, 61):
            strut(m, (x, -46, 0), (.83*x, 116, 0), 21, colour=copper)
        m.box(-95, 95, 94, 121, -14, 14, colour=copper)
        m.box(-109, 109, 121, 134, -21, 21, colour=iron)
    firs(m, [(-114, -91, 100, 76), (-59, -90, 128, 101), (70, -90, -337, 113)])


def terramax(m):
    # A river between two ranks of modernist towers. The needle and
    # the staggered rooflines are readable even when seen end-on.
    m.move((-106, -95, -269), -14)
    m.box(-91, 168, -18, 0, -232, 234, colour=rgb('285893'), taper=.89)
    for x, z, w, h in [(-112, -344, 49, 153), (2, -397, 38, 218), (101, -320, 45, 97),
                        (132, -155, 36, 168), (-86, -69, 47, 116), (-142, 7, 32, 82)]:
        m.move((x, -90, z), 15)
        m.box(-w, w, 0, h, -w, w, colour=rgb('447c91'))
        m.box(-w, w, h, h+24, -w, w, colour=silver, taper=.69)
    m.move((-246, -112, 273))
    m.lathe([(36, 0), (18, 184), (78, 217), (70, 249), (13, 264), (0, 404)], 8,
            colour=[silver, iron, copper, silver, copper])
    for z in (104, 358):
        m.move((-432, -42, z))
        m.box(-59, 59, -33, 0, -20, 20, colour=copper)


def korrodera(m):
    # A bank of cooling towers and a striped pair of stacks feed the
    # refinery. Leave the knotted highway interchange in the clear.
    m.move((-159, -102, 226))
    m.box(-84, 90, -18, 0, -161, 154, colour=iron)
    for x, z, h in [(-165, 288, 167), (-166, 135, 224), (126, 119, 118)]:
        m.move((x, -99, z), scale=(1, h/200, 1))
        m.lathe([(73, 0), (41, 120), (50, 193), (48, 209), (35, 209), (27, 159), (0, 159)], 7,
                colour=[rgb('916251'), rgb('976a51'), copper, brass, iron, iron])
    m.move((-132, -127, -178), 15)
    m.box(-54, 54, 0, 65, -112, 113, colour=iron)
    for x, z, h in [(-162, -224, 310), (-105, -133, 233)]:
        m.move((x, -113, z))
        m.lathe([(28, 0), (20, h-88), (19, h-58), (18, h-26), (17, h), (0, h)], 6,
                colour=[copper, silver, copper, silver, iron])
    for z in (-305, -182, -59):
        m.move((415, -91, z))
        m.lathe([(62, 0), (62, 67), (21, 99), (0, 99)], 6, colour=[iron, rgb('97523d'), brass])


def arridos(m):
    # A sandstone arch and eroded buttes. Broad ochre shelves end in
    # contrasting sunlit caprock on both sides of the long descent.
    sand, oxide = rgb('d18a46'), rgb('974137')
    for x, z, r, h in [(-99, -65, 110, 195), (-40, 91, 76, 121), (219, 98, 87, 151),
                        (289, 215, 64, 95), (-136, -407, 65, 126)]:
        m.move((x, -110, z), 26, (r, h, r))
        m.lathe([(1, 0), (.56, .35), (.46, .86), (.53, .87), (.51, 1), (0, 1)], 5,
                colour=[sand, oxide, oxide, sand, rgb('edb364')])
    m.move((65, -62, 323), -23)
    for side in (-1, 1):
        x = side*87
        m.box(x-41, x+41, -42, 108, -41, 41, colour=oxide, taper=.73)
        strut(m, (x, 97, 0), (side*26, 147, 0), 54, colour=sand)
    m.box(-102, 102, 133, 169, -44, 44, colour=sand, taper=.85)


def silverstream(m):
    # Jagged blue ice against the mauve road. Separate glacial spurs
    # expose the negative spaces between the braided routes.
    for x, z, w, d, h, angle in [(-50, -243, 138, 171, 271, 12), (-57, 9, 113, 161, 198, -8),
                                  (-63, 330, 111, 152, 155, 8), (337, 94, 97, 243, 208, -14),
                                  (-410, 282, 101, 195, 184, 17), (-379, -434, 104, 142, 161, -15)]:
        ridge(m, (x, -123, z), (w, h, d), angle, rgb('5386bb'), rgb('caf3fa'))
    for x, z, h in [(-125, 149, 86), (-68, 182, 121), (12, -37, 103), (12, 83, 67)]:
        m.move((x, -106, z), 22, roll=-16)
        m.lathe([(42, 0), (26, h*.74), (0, h)], 4, colour=[rgb('468fb7'), rgb('a4d8e2')])


def firestar(m):
    # A caldera and the landing field. Three lobes of the habitat
    # share a base, low enough to see the loop curling behind them.
    basalt, lava = rgb('743e56'), rgb('ed4825')
    m.move((9, -112, -292), 20, (1, 1, .91))
    m.lathe([(205, 0), (119, 92), (77, 190), (55, 182), (36, 139), (0, 140)], 9,
            colour=[basalt, rgb('9f4034'), lava, lava, brass])
    ridge(m, (354, -102, -550), (113, 145, 114), 8, basalt, copper)
    m.move((111, -109, 170), 9)
    m.box(-131, 144, 0, 19, -117, 110, colour=iron, taper=.84)
    for x, z, r in [(58, 128, 74), (185, 143, 48), (144, 226, 39)]:
        m.move((x, -92, z), scale=r)
        m.lathe([(1, 0), (1, .72), (.73, 1.38), (0, 1.63)], 7, colour=[copper, silver, rgb('7593bc')])
    m.move((323, -111, 186), roll=19)
    m.box(-10, 10, 0, 159, -10, 10, colour=copper)
    m.lathe([(12, 154), (97, 206), (84, 207), (0, 173)], 7, colour=[iron, silver, rgb('93b0c7')])


def models():
    for design in (altima, karbonis, terramax, korrodera, arridos, silverstream, firestar):
        m = Model(design.__name__, Light(sun=(-.7, .72, .4), strength=.71), pivot=(0, 0, 0))
        design(m)
        yield m


if __name__ == '__main__':
    out = Path(__file__).resolve().parents[2] / 'assets' / 'landmarks'
    out.mkdir(exist_ok=True)
    for model in models():
        data, report = write([model], [])
        print(*report[0])
        (out / (model.name + '.prm')).write_bytes(data)
