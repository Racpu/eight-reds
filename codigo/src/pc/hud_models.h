#ifndef HUD_MODELS_H
#define HUD_MODELS_H

#include <stdbool.h>

#include "types.h"

// The star, the coin and the head of the player next to the numbers, as the models of the game instead of flat images.
// They return false if the image has to be drawn. x and y are those of the image, from the bottom of the screen.

bool hud_model_star(s32 x, s32 y, s32 count);
bool hud_model_coin(s32 x, s32 y, s32 count);
bool hud_model_red_coin(s32 x, s32 y, s32 count);
bool hud_model_player(s32 x, s32 y, s32 lives, s32 wedges);

// For the frame of the update itself, after the one halfway to it
void hud_models_patch_interpolated(void);

#endif
