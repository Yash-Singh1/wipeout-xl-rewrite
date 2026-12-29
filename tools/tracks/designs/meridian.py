"""DS-1 MERIDIAN. The lap: Down the trench between the towers; up and over; straight down the shaft; round the core; out by the pipes and the blast door; round the dish; down into the trench."""
import math

import numpy as np

from kit import *
from kit import place, roads, sky
from kit.paint import *

K = 1000


def plan():
    r=Road(corners((0,0,4,0,'line'),(0,46,4,20,'tw1'),(9,68,4,14,'tw2'),(-3,92,4.5,14,'tw3'),(0,120,7,20,'climb'),(14,152,14,13,'over'),(46,158,23,0,'brink'),(94,158,1.5,0,'floor'),helix(106,130,28,0,205,1.5,3.5,'k'),
      (68,114,4.5,7,'pipe1'),(58,88,5.5,6.4,'pipe2'),(80,72,7,5.4,'door'),(66,42,11,8,'door2'),(46,14,15,14,'surface'),helix(30,-84,30,55,270,15,15,'d'),(0,-80,15.6,0,'lip'),(0,-48,4.5,0,'down')),smoothing=950,max_bank=34)
    r.height('d2',11.5*K)
    r.jump('lip+4000',19000,8500,400)
    for p,w in (('line+9000',3500),('tw1',3000),('tw3',3000),('climb',3500),('brink',3500),('floor',3500),('k0',6000),('k4',6000),('pipe1-9000',3500),('pipe2',3500),('door',4600),('door2',3700),('d0-9000',3700),('d1',5600),('d3',5600),('lip',4200),('down+4000',4600),('down+16000',3500)): r.width(p,w)
    r.pit_lane('down+3000','line-13000')
    return r.build()


def pads(r):
    for p,side in (('line+8000','l'),('tw1-9000','r'),('tw3+9000','b'),('over-6000','r'),('floor','b'),('k1','r'),('k2','l'),('k3','r'),('pipe2+9000','l'),('door2+9000','r'),('surface+9000','b'),('d1','r'),('d2','r'),('d3','r')): r.speed(p,side,2)


def make():
    road = plan()
    light = Light()
    t = Track('DS-1 MERIDIAN', 'meridian', 3, 4, road, light)
    raise NotImplementedError('its looks')
