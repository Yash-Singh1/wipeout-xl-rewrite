"""HADAL DEEP. The lap: The station's glass tube; the reef's swells; down the wall in long esses; the smokers; the wreck; up in the vent's stream; over the trench; home."""
import math

import numpy as np

from kit import *
from kit import place, roads, sky
from kit.paint import *

K = 1000


def plan():
    r=Road(corners((0,0,17,0,'line'),(0,44,17,16,'reef'),(20,70,18,14,'kelp'),(20,108,18,12,'crest'),(46,130,17,14,'brink'),(76,122,13,9,'wall1'),(92,142,10,9,'wall2'),(118,128,6.5,9,'wall3'),(116,100,3,9,'wall4'),(134,80,1,9,'floor'),(124,54,0.6,7,'smoke1'),(140,34,0.8,7,'smoke2'),(132,4,1.5,5.2,'wreck'),
      (100,14.4,1.5,8,'keel'),helix(80,-2,14,0,-450,2,16.5,'v'),(66,-14,17.3,0,'over'),(66,-62,13.5,12,'far'),(46,-84,14.5,9,'glass'),(22,-74,16,8,'glass2'),(4,-86,17,8,'glass3'),(0,-54,17,12,'home')),smoothing=950,max_bank=26)
    for i,h in enumerate((18.9,16.6,19.3,16.8,19.4)): r.height('kelp+%d'%(2000+7000*i),h*K)
    r.jump('over+3000',15000,3200)
    for p,w in (('smoke1-9000',3500),('floor',4400),('smoke2',4400),('wreck',5000),('keel',3500),('far-9000',4600),('far+9000',3500)): r.width(p,w)
    r.pit_lane('home+6000','line-13000')
    return r.build()


def pads(r):
    for p,side in (('line+8000','l'),('reef+4000','r'),('brink-6000','r'),('brink+9000','l'),('wall2-5000','l'),('wall3','r'),('floor-6000','r'),('smoke2+9000','l'),('keel','l'),('v1','l'),('v3','l'),('v5','l'),('v7','l'),('over-1000','b'),('far+4000','r'),('glass3+9000','l')): r.speed(p,side,2)


def make():
    road = plan()
    light = Light()
    t = Track('HADAL DEEP', 'hadal', 2, 2, road, light)
    raise NotImplementedError('its looks')
