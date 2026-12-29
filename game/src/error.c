#include <stdio.h>
#include "functions.h"

extern short CurrentScreen;

void Error(char *string, short errorLevel)
{
    short i;

    if (errorLevel != NonFatal && errorLevel >= Fatal) {
        if (errorLevel == Fatal) {
            fprintf(stderr, "Error: %s\n", string); /* Port: the console only stopped */
            i = 0;
            do {
                ClearOTagR(OT[CurrentScreen], 0x2000);
                ClearOTagR(OT2[CurrentScreen], 0x640);
                /* Port: the original also linked the never assigned screenPrim[CurrentScreen] here, which crashes natively */
                Swap();
                i++;
            } while (i < 2);
            exit(1);
        }
    }
}
