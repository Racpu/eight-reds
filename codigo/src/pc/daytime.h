#ifndef DAYTIME_H
#define DAYTIME_H

// Before the scene is drawn: moves the sun in the levels that have day and night
void daytime_update(void);
// Changes the haze, once it is known
void daytime_tint_haze(void);
// Refreshes god rays, castle skylight and heat haze once weather & open_sky are known
void daytime_update_atmosphere(void);

#endif
