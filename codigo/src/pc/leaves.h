#ifndef LEAVES_H
#define LEAVES_H

#include <PR/ultratypes.h>
#include "types.h"

// Leaves that the wind carries, that fall to the ground and stay there until something moves them. The renderer only has to
// draw what is in gSceneEffects.particles.

// Once for each update of the game, after the heights of the ground are known. The amount is 0 to about 1.
void leaves_update(f32 amount, const f32 *wind, Vec3f center, Vec3f camPos);

// Something that comes down hard blows them away. The strength is 1 for a jump.
void leaves_push(f32 x, f32 y, f32 z, f32 radius, f32 strength);

// Shakes broadleaf trees near (x, y, z) so a cluster of leaves detaches from their canopies.
void leaves_shake_trees(f32 x, f32 y, f32 z, f32 radius, s32 count);

// Current smooth wind gust strength (0 to 1), synchronized with sweeping ground leaves and canopy sheds.
f32 leaves_gust_strength(void);

#endif
