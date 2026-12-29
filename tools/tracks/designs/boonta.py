"""BOONTA EVE. The lap: Out of the arena over the flats, either side of the big mesa; the narrows; the dark cave; up round the dune bowl's rim; the coil down; the chute; the needle; the Hutt Flats home."""
import math

import numpy as np

from kit import *
from kit import place, roads, sky
from kit.paint import *

K = 1000


def plan():
    r=Road(corners((0,0,3,0,'line'),(0,34,3,30,'flats'),(-10,84,4,30,'mesa'),(-28,116,6,13,'canyon'),(-56,122,8,8,'n1'),(-70,100,8.5,6.2,'n2'),(-93,106,7.5,6.2,'n3'),(-101,128,6,7,'n4'),(-128,130,3,9,'cave'),(-142,106,1,8.5,'cave2'),
      (-134,84,0.5,12,'out'),helix(-110,56,24,270,90,1,13,'b'),(-86,64,13.4,0,'rim'),helix(-74.5,70,11.5,270,810,13.2,5,'c'),
      (-63,56,5.6,0,'chute'),(-63,4,1.6,0,'under'),(-63,-22,2.4,6.3,'needle'),(-42,2,4,6.3,'thread'),(-38,-46,3,16,'hutt'),(-16,-72,2.6,16,'hutt2'),(0,-46,3,18,'home')),smoothing=950,max_bank=30)
    r.jump('chute+3000',11000,2600)
    for p,w in (('n1-8000',3500),('n1',3100),('n4',3100),('cave-6000',3500),('b0-6000',3500),('b0',5000),('b3',5000),('rim',3500),('under',3500),('needle',4900),('thread',4300),('thread+9000',3500),('hutt',5200),('hutt2',5200),('home-6000',3500)): r.width(p,w)
    r.fork('flats+9000','canyon-11000',12000)
    r.pit_lane('home-5000','line-14000')
    return r.build()


def pads(r):
    for p,side in (('line+8000','r'),('flats+6000','r'),('mesa','b'),('canyon+12000','r'),('cave','l'),('out','l'),('b1','r'),('b2','r'),('b3','r'),('c3','r'),('c7','r'),('chute-2000','b'),('thread+9000','l'),('hutt-9000','r'),('hutt+4000','l'),('hutt2+4000','l')): r.speed(p,side,2)


def make():
    road = plan()
    light = Light()
    t = Track('BOONTA EVE', 'boonta', 1, 1, road, light)
    raise NotImplementedError('its looks')
