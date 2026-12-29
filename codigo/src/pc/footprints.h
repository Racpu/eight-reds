#ifndef FOOTPRINTS_H
#define FOOTPRINTS_H

#include <stdbool.h>

#include "types.h"

// Marks that the player leaves on the ground, drawn by the renderer from gSceneEffects.

void footprints_step(struct MarioState *m, bool left);
void footprints_land(struct MarioState *m); // With both feet
void footprints_pound(struct MarioState *m); // On his behind, from high above
void footprints_stuck_in_ground(struct MarioState *m, s32 stage); // 0=plunge, 1=wiggle, 2=pop-out, 3=land beside hole
bool footprints_splashes(struct MarioState *m); // Whether he stands in mud or in a puddle
void footprints_update(struct MarioState *m); // Once per update of the game

#endif
