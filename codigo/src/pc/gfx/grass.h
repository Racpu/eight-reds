#ifndef GRASS_H
#define GRASS_H

#include <stddef.h>
#include <stdint.h>

// Blades of grass that grow on the lawns of the levels. They are spread over the triangles again in every frame,
// always in the same places, and only where the camera looks.

#define GRASS_RANGE 3800.0f // No grass blades further away than this
#define GRASS_FULL 650.0f   // Fewer but wider blades from here on
#define PROP_RANGE 11000.0f // Flowers, bushes, mushrooms and rocks stay visible across the whole level
#define PROP_FULL 5200.0f   // Full density of flowers, bushes and rocks out to far distance (no pop-in while walking)

// A few blades together. Must match struct Tuft in gfx_metal.m
struct GrassTuft {
    float position[3];
    uint16_t rank; // Those with a high rank disappear first with the distance
    uint16_t random;
    uint8_t shade[4]; // The light of the level, and how much fog there is
    int8_t lean[4];   // x and z of the normal of the ground, then where something pushes the blades to
};

// Sets the camera and what stands on the grass from gSceneEffects
void grass_begin(float aspect, float spacing, float full, float range);

// Returns the tufts on a triangle in world coordinates, valid until the next call.
// Each corner has the color of the light and the amount of fog. The grass moves along with the origin, and turns
// around it: turn has the cosine and the sine of the angle.
const struct GrassTuft *grass_on_triangle(const float origin[3], const float turn[2], const float corners[3][3], const float shades[3][4], size_t *count);

// Leaves only the flowers around the castle that belong to a meadow. Returns how many are left at the beginning of the tufts.
size_t grass_keep_meadows(size_t count);

// Keeps natural organic clusters of wildflowers on outdoor lawns outside the castle.
size_t grass_keep_wild_details(size_t count);

// Keeps natural organic clusters of sculpted 3D rocks, pebbles and crystals across all outdoor biomes.
size_t grass_keep_rocks(size_t count, bool castle_grounds, bool sparse_biome);

// The same for the upright sides of a flower bed, where leaves hang out
const struct GrassTuft *grass_on_side(const float origin[3], const float corners[3][3], const float shades[3][4], size_t *count);

#endif
