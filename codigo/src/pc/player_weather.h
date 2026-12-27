#ifndef PLAYER_WEATHER_H
#define PLAYER_WEATHER_H

#include "types.h"

// What the weather and the water do to the player: he gets wet, snow stays on him and his cap bends in the wind.
// Drawn by the renderer from gSceneEffects. Strong wind also pushes him a little, unless that is turned off.

// A foot comes down. The strength is 1 when he runs, and more when he lands.
void player_weather_step(struct MarioState *m, float strength);
void player_weather_pound(struct MarioState *m); // A ground pound

void player_weather_update(struct MarioState *m); // Once per update of the game

#endif
