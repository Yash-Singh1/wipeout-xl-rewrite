"""SHIN KOWLOON. The lap: The expressway; two street corners; the mall, by either of its halves; four roofs; down the face of the tower; the alley and round the temple; the harbour."""
import math

import numpy as np

from kit import *
from kit import place, roads, sky
from kit.paint import *

K = 1000


def plan():
    r=Road(corners((0,0,8,0,'line'),(0,56,8,5.4,'c1'),(-32,56,8.5,5,'c2'),(-32,96,10,6,'c3'),(-98,96,13,7,'c4'),(-98,70,19,30,'roof0'),(-90,48,20,16,'roof1'),(-99,24,19.4,16,'roof2'),(-90,0,18.8,16,'roof3'),(-97,-24,18.2,14,'roof4'),(-97,-72,2,0,'street'),(-97,-90,1.6,5.4,'alley'),
      (-58,-90,2,5.4,'alley2'),(-56,-50,4,7,'temple'),(-41,-50,4.4,7,'temple2'),(-38,-98,4,7,'quay'),(-6,-106,5.5,14,'harbour'),(0,-66,8,14,'home')),smoothing=850,max_bank=16)
    for i,p in enumerate(('roof0+7000','roof1+7000','roof2+7000','roof3+7000')): r.jump(p,5600+300*i,900,350)
    for p,w in (('c1',3900),('c4',3900),('street',3500),('street+9000',3000),('alley2+8000',3000),('temple-8000',3900),('temple',5000),('temple2',5000),('temple2+9000',3500),('harbour',4400),('home-9000',3500)): r.width(p,w)
    r.fork('c3+9000','c4-9500',10500)
    r.pit_lane('home','line-13000')
    return r.build()


def pads(r):
    for p,side in (('line+8000','r'),('line+30000','l'),('c2+12000','r'),('c3+20000','b'),('c4+8000','r'),('roof0+2000','l'),('roof2','r'),('roof4+6000','b'),('street+4000','r'),('alley+14000','l'),('temple2+14000','r'),('quay+8000','r'),('harbour+6000','l')): r.speed(p,side,2)


def make():
    road = plan()
    light = Light()
    t = Track('SHIN KOWLOON', 'kowloon', 2, 3, road, light)
    raise NotImplementedError('its looks')
