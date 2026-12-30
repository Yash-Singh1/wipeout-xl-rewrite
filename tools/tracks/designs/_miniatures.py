"""Silhouettes for the rotating course previews. All distances after placement
are in menu units so even the smallest landmarks read at console resolution."""
import numpy as np
from kit import place, strut
from kit.paint import rgb

steel, cream, red, dark, gold = map(rgb, ('a4b1ca', 'ffe8b4', 'f54821', '344566', 'ffb728'))


def karman(m, road, project):
    for at in (17.24, 17.61):
        m.move(project(road.point(road.s(at))), place.heading(road, at))
        # A clear opening through both docking rings.
        for i in range(12):
            a, b = np.pi*i/6, np.pi*(i+1)/6
            p = lambda t, r, z: (r*np.sin(t), 20+r*np.cos(t), z)
            for z in (-10, 10):
                m.face([p(a,57,z),p(a,81,z),p(b,81,z),p(b,57,z)],
                       colour=gold if i%3==0 else steel, both=True, lit=False)
            for r in (57,81):
                m.face([p(a,r,-10),p(b,r,-10),p(b,r,10),p(a,r,10)],colour=dark,both=True)
    m.move(project(road.point(road.s(5.42), -14300)))
    m.lathe([(22,-50),(22,95),(15,129),(0,154)],8,colour=[steel,cream,red])
    for at in (1, 11, 23):
        m.move(project(road.point(road.s(at))),place.heading(road,at))
        m.box(-105,105,-33,-17,-6,6,colour=steel)
        for x in (-78,78):
            m.box(x-27,x+27,-29,-21,-50,50,colour=rgb('447aff'),lit=False)


def theed(m, road, project):
    copper = rgb('4aa48c')
    for at, side, scale in ((2,1,.65),(5.7,-1,1),(8,-1,.7),(16,1,.9),(21,1,.6)):
        m.move(project(road.point(road.s(at), side*15300)), scale=scale)
        m.lathe([(49,-80),(42,48),(50,52),(50,66),(39,67),(30,96),(0,114)],8,
                colour=[cream,steel,cream,cream,copper,copper])
        m.box(-4,4,100,144,-4,4,colour=gold)
    for at in (5.22,10.63,19.54):
        m.move(project(road.point(road.s(at))), place.heading(road, at))
        for x in (-43,43):
            m.box(x-9,x+9,-79,54,-12,12,colour=cream)
        m.box(-57,57,54,76,-17,17,colour=copper)
        m.box(-34,34,-90,-18,-5,5,colour=rgb('68cbef'),lit=False)


def kobe(m, road, project):
    for at in (16.26,16.72):
        m.move(project(road.point(road.s(at))),place.heading(road,at))
        for side in (-1,1):
            strut(m,(side*42,-74,0),(side*11,141,0),16,colour=cream)
            for z in (-74,74):
                strut(m,(side*12,126,0),(side*23,0,z),5,colour=gold,lit=False)
        m.box(-26,26,60,74,-9,9,colour=red)
    for at in (3,9,10.5,19.68):
        m.move(project(road.point(road.s(at))),place.heading(road,at))
        m.box(-68,-46,-64,105,-12,12,colour=red)
        m.box(-92,90,70,87,-12,12,colour=gold)
        strut(m,(-53,104,0),(76,85,0),6,colour=steel)
        for j in range(3):
            m.box(35,72,-49+j*26,-24+j*26,-42,42,colour=(steel,red,dark)[j])


def hekla(m, road, project):
    for x,z,k in ((79000,67000,1),(55500,46000,.55),(103000,51000,.48)):
        m.move(project(np.array((x,0,z))),scale=k)
        m.lathe([(127,-87),(81,32),(43,129),(31,125),(0,115)],9,
                colour=[dark,rgb('985146'),red,gold])
    for at in (3,11,15,22):
        m.move(project(road.point(road.s(at),12500)))
        m.lathe([(37,-72),(24,24),(17,54),(22,77),(0,77)],6,colour=[steel,cream,red,dark])
        m.box(30,44,-35,114,-8,8,colour=red)


def tibanna(m, road, project):
    m.move(project(np.array((128000*.74,0,152000*.74))))
    m.lathe([(8,-161),(41,-72),(38,62),(56,90),(30,111),(0,179)],10,
            colour=[red,steel,gold,cream,red])
    for at in (2,7,23,27,33):
        m.move(project(road.point(road.s(at),-14100)))
        m.lathe([(0,-105),(17,-42),(52,-7),(54,9),(23,22),(10,64),(0,102)],7,
                colour=[dark,red,gold,cream,steel,cream])
