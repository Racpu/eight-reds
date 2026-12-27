#ifndef TREES_H
#define TREES_H

#include <stddef.h>
#include <stdint.h>

// Trees with a trunk, branches and leaves, as large as the flat images of the original.

#define TREE_VARIANTS 3
#define TREE_IMAGE_SIZE 512
#define TREE_IMAGES 3

enum TreePart { TREE_BARK, TREE_TWIG, TREE_NEEDLES, TREE_FROND, TREE_NUT, TREE_CORE };

// Must match struct TreeVertex in tree_source
struct TreeVertex {
    float position[3];
    float center[3];  // Of the leaves on the same image
    float normal[3];  // For the light: that of the whole crown more than that of a leaf
    float face[3];    // Of the image itself
    float uv[2];
    float open;       // How much light gets there, 0 to 1
    float flex;       // How far the wind moves it, 0 to 1
    float phase;      // Different for each image or branch
    float part;
    float rank;       // From a distance, those with a high one are left out
    float dry;
};

struct TreeMesh {
    struct TreeVertex *vertices;
    uint32_t *indices;       // First those of the wood, then the leaves by rank
    size_t num_vertices, num_indices, num_wood_indices;
};

// The arrays belong to the caller
void tree_mesh(int kind, int variant, struct TreeMesh *mesh);

// Leaves of a kind, seen from above. Red: brightness, green: where snow stays, blue: how much light shines through, alpha: shape
void tree_image(int image, uint8_t *pixels);

#endif
