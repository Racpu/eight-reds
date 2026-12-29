#ifndef DAYTIME_H
#define DAYTIME_H

#include <stdbool.h>

// Before the scene is drawn: moves the sun in the levels that have day and night
void daytime_update(void);
// Changes the haze, once it is known
void daytime_tint_haze(void);
// Refreshes god rays, castle skylight and heat haze once weather & open_sky are known
void daytime_update_atmosphere(void);
// Returns current 24-hour game clock (hour 0..23, minute 0..59) for outdoor HUD display
void daytime_get_clock_hm(s32 *outHour, s32 *outMin);
// Resets world time back to bright morning when starting a new session from File Select
void daytime_reset_new_session(void);
// Photo Mode helpers to inspect & scrub exact normalized time of day (0..1)
f32 daytime_get_time(void);
void daytime_set_time(f32 t);
// Predicts night/sunset state `offsetSeconds` into the future for the weather forecast HUD
void daytime_get_phase_ahead(f32 offsetSeconds, bool *outNight, bool *outSunset);

#endif
