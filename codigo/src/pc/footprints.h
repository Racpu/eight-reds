#ifndef FOOTPRINTS_H
#define FOOTPRINTS_H

#include <stdbool.h>

#include "types.h"

// Marks that the player leaves on the ground, drawn by the renderer from gSceneEffects.

void footprints_step(struct MarioState *m, bool left);
void footprints_land(struct MarioState *m); // With both feet
void footprints_pound(struct MarioState *m); // On his behind, from high above
bool footprints_splashes(struct MarioState *m); // Whether he stands in mud or in a puddle
void footprints_update(struct MarioState *m); // Once per update of the game

#endif
