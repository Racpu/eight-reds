#ifndef PLAYER_WEATHER_H
#define PLAYER_WEATHER_H

#include "types.h"

// What the weather and the water do to the player: he gets wet, snow stays on him and his cap bends in the wind.
// Drawn by the renderer from gSceneEffects. Strong wind also pushes him a little, unless that is turned off.

// A foot comes down. The strength is 1 when he runs, and more when he lands.
void player_weather_step(struct MarioState *m, float strength);
void player_weather_pound(struct MarioState *m); // A ground pound
void player_weather_snow_bury(struct MarioState *m, s32 stage); // 0=plunge, 1=wiggle, 2=pop-out

void player_weather_update(struct MarioState *m); // Once per update of the game

// Procedural joint rotation offsets (previous and current update, for 60 FPS interpolation)
// while the player shakes off water/snow or brushes off mud.
void player_weather_joint_offset(int joint, s16 prev[3], s16 curr[3]);

#endif
