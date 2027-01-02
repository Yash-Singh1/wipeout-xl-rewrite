/* Port: the debug console's track launcher (portcourse.c). */
#ifndef PORTCOURSE_H
#define PORTCOURSE_H

#include "functions.h"

int  PortCourseWanted(void);   /* a course has been asked for: whatever is running gives way */
void PortCourseLaunch(ConfigData *config, int attract);
int  PortCourseLaunched(void); /* the race was begun by it: no records or medals */
void PortCourseLeft(ConfigData *config);

#endif
