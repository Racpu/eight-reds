#ifndef SMOOTH_EDGES_H
#define SMOOTH_EDGES_H

#include <stdbool.h>
#include <stdint.h>

// Finds out which faces of the levels meet, to round the edges between them when they are lit, and to hide the line
// where two textures meet.
// The shapes themselves stay as they are, because the player walks on the original ones.

struct SmoothTriangle {
    float corners[3][3];   // Normals, averaged with those of the faces that meet at a slight angle
    // Up to 4 sharp edges, also of the flat triangles next to this one: a surface of two triangles is rounded as a whole
    float neighbors[4][3]; // Normals of the faces behind them, or 0
    float distances[3][4]; // From each corner to each edge
    float seams[4];        // How much brighter each color is behind each edge, see pack_seam in smooth_edges.c. 0 without a seam.
    float boundary_mask;   // Bitmask (0..15) of edges[0..3] that are non-coplanar boundaries (walls, cliffs, slopes, ledges)
};

// What a triangle looks like, or its texture is NULL when it's not known or has nothing to do with the ones next to it
struct SeamLook {
    const void *texture;
    bool fixed; // Where its vertices say, not part of an object
    float colors[3][3]; // At the corners: the average of the texture, with the light
};

// Whether these vertices belong to the game itself. Replacement models are smooth already.
bool smooth_edges_wanted(const void *vertices);

// Remembers a triangle. Finds its edges if out is not NULL.
void smooth_edges_triangle(const int16_t *positions[3], const float normal[3], const struct SeamLook *look, struct SmoothTriangle *out);

#endif
