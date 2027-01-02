/* Port: XL's unused track when it is dressed (portnew.c): the crossings over its gaps, and its long sections. */
#ifndef PORTCROSS_H
#define PORTCROSS_H

void PortCrossReset(void);
int  PortCross(ShipData *ship);     /* moves a ship over a gap; 0 when the game is to move it */
int  PortCrossing(ShipData *ship);  /* keeps a crossing ship's section */
int  PortInCrossing(ShipData *ship);
TrackSection *PortNearSection(TrackSection *s, VECTOR pos, int flatten, int *distance); /* NULL: the game looks */
int  PortPadPush(int push);         /* a speed pad's push in one frame */
int  PortSectionGap(int sections);  /* a count of sections as XL's own, half as long */

#endif
