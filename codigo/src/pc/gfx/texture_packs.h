#ifndef TEXTURE_PACKS_H
#define TEXTURE_PACKS_H

// The same as hd_textures.h, for bgfx instead of Metal.
// Replacement textures from folders in "texturas", next to the settings. Each folder holds images with the same paths as
// in this repository, optionally inside "gfx", and maybe materiais.txt, see tools/make_texture_pack.m

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <bgfx/c99/bgfx.h>

#define HD_SHAPE_SIZE 256

// An image that is loaded when it's used, and forgotten when it hasn't been for a while. Is never freed itself.
struct HdImage {
    bgfx_texture_handle_t handle; // Only while it's ready
    int width, height, mips;
    int state; // Private from here on
    uint32_t last_used;
    char *path;
    const uint8_t *file; // Used instead of the path, with this size
    uint32_t file_size;
    int sky_tile; // Only this one of a whole sky, or -1
    uint8_t *pixels;
    // If it has holes: how solid each pixel of a small version is, at most HD_SHAPE_SIZE wide and high. Stays when it's forgotten.
    uint8_t *shape;
    int shape_width, shape_height;
    struct HdImage *next;
};

// Surfaces with relief, made from photographs instead of an image for the texture
struct HdMaterialPart {
    int mapping; // 0 = like the original, 1 = upright on walls, 2 = projected from all sides
    float size;  // In the world
    float depth; // Part of the size
    float tint[3];
    float round; // How far from an edge the surface already bends towards the next one, or 0
    float gloss; // How much light it reflects, 0 to 1
};
struct HdMaterial {
    char *name;
    struct HdMaterialPart parts[2];
    int mode; // 0 = replaces the original, 1 = is multiplied with it, 2 = parts[0] on what is green and parts[1] elsewhere,
              // 3 = an image like the original with its own relief, 4 = the same with parts cut out
    float metal, rust; // How much it reflects its surroundings, for modes 3 and 4
    bool cool;         // Only what is not red, orange or yellow is metal
    float repeat[2];   // Per repetition of the original, for mapping 0
    struct HdImage *colors[2], *reliefs[2];
};

void hd_textures_init(void);

// Hands images that were read to the renderer, and forgets old ones. Once in each frame.
void hd_textures_poll(void);

// Whether an image can be drawn now. Otherwise it starts to load.
bool hd_image_ready(struct HdImage *image);

// Whether all images of a material can be drawn now
bool hd_material_ready(struct HdMaterial *material);

// Returns the material for the data of an original texture, or NULL. Some have another one for when grass grows on them.
struct HdMaterial *hd_textures_material(const uint8_t *data, size_t size, bool overgrown);

// Returns the material made of a single photo of the texture pack in use, or NULL
struct HdMaterial *hd_textures_photo(const char *name);

// Returns the image that replaces a texture, or NULL
struct HdImage *hd_textures_find(const uint8_t *data, size_t size);

// Whether this is an original texture of the railings in the castle
bool hd_textures_railing(const uint8_t *data, size_t size);

// Whether this is an original texture of gratings, grilles or chains
bool hd_textures_bars(const uint8_t *data, size_t size);

// Whether this is an original texture of short grass (1), flowers (2) or the sides of a flower bed (3)
int hd_textures_lawn(const uint8_t *data, size_t size);

// Whether this is an original texture of water. Returns which one, from 1 on, or 0.
int hd_textures_water(const uint8_t *data, size_t size);

// Whether this is an original texture of the round shadow below a tree
bool hd_textures_tree_shadow(const uint8_t *data, size_t size);

#endif
