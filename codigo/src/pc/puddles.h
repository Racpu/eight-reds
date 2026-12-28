#ifndef PUDDLES_H
#define PUDDLES_H

#include <stdbool.h>
#include "types.h"

// Rain fills the hollows of flat ground with water. Where grass or earth is below, it turns to mud, which stays for
// a while after the water is gone. How much of both there is is in gSceneEffects, and is kept up to date by weather.c.

// Both are 0 to 1, for where someone stands
float puddles_water_under(struct MarioState *m);
float puddles_mud_under(struct MarioState *m);
void puddles_add_ripple(float x, float z, float strength);
void puddles_update_ripples(void);

#endif
