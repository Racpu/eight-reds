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
// Resets initial sunny Castle startup window when starting a new session from File Select
void weather_reset_new_session(void);
// Real weather forecast icon IDs for the 3-slot HUD (Now / Next / Upcoming)
enum WeatherForecastIcon {
    WFORECAST_SUN = 0,
    WFORECAST_PARTLY_CLOUDY,
    WFORECAST_CLOUDY,
    WFORECAST_SUNSET,
    WFORECAST_MOON,
    WFORECAST_RAIN,
    WFORECAST_STORM,
    WFORECAST_SNOW,
    WFORECAST_SAND,
    WFORECAST_RAINBOW,
    WFORECAST_FOG,
    WFORECAST_COUNT
};
void weather_get_forecast(s32 outIcons[3]);
// What falls on someone who stands there (0 to 1, and nothing under a roof) and the wind, in units per update
struct WeatherHere {
    f32 rain, snow;
    Vec3f wind;
};
void weather_at(Vec3f pos, struct WeatherHere *here);
// Whether it rains here, or soon will, so that they are not around
s32 weather_keeps_butterflies_away(void);
enum FootstepSurface {
    STEP_SURF_NONE = 0,
    STEP_SURF_GRASS,
    STEP_SURF_SNOW,
    STEP_SURF_SAND,
    STEP_SURF_WATER,
    STEP_SURF_WOOD,
    STEP_SURF_METAL,
    STEP_SURF_STONE,
};

// Triggers a subtle surface-matched footstep foley layer (only active when ambient audio is enabled)
void weather_footstep_sound(s32 surface, f32 strength);
// Adds the sound of rain, wind, indoor reverb and footsteps. Interleaved stereo samples.
void weather_mix_audio(s16 *samples, s32 numFrames);

#endif
