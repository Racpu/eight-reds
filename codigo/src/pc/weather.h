#ifndef WEATHER_H
#define WEATHER_H

#include <PR/ultratypes.h>
#include <PR/gbi.h>
#include "types.h"

// Whether the weather replaces the original snow in this area
s32 weather_replaces_original_snow(void);
// Updates the particles and returns a display list that draws them, or NULL
Gfx *weather_render(Vec3f camPos, Vec3f camFocus);
// Sets the haze and light of the current level
void weather_update_scene_effects(void);
// What falls on someone who stands there (0 to 1, and nothing under a roof) and the wind, in units per update
struct WeatherHere {
    f32 rain, snow;
    Vec3f wind;
};
void weather_at(Vec3f pos, struct WeatherHere *here);
// Whether it rains here, or soon will, so that they are not around
s32 weather_keeps_butterflies_away(void);
// Adds the sound of rain and wind. Interleaved stereo samples.
void weather_mix_audio(s16 *samples, s32 numFrames);

#endif
