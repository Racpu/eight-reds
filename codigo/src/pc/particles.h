#ifndef PARTICLES_H
#define PARTICLES_H

#include <PR/ultratypes.h>
#include "types.h"

// What the renderer needs to draw rain, snow, sand, leaves, bubbles and so on. Where each particle is follows from
// the time and its number, so the game only keeps track of how far the wind has carried them.

// Once for each update of the game. The weather is one of enum SceneWeatherKind.
void particles_update(s32 weather, f32 amount, f32 wind, f32 leaves, Vec3f camPos, Vec3f forward);

// Something that throws up water, snow or sand. The strength is about 1 for a jump.
void particles_burst(s32 kind, f32 x, f32 y, f32 z, f32 strength);

#endif
