#ifndef HD_TEXTURES_H
#define HD_TEXTURES_H

#import <Metal/Metal.h>

#include <stdint.h>

// Replacement textures from folders in ~/Library/Application Support/sm64-port/texturas.
// Each folder holds images with the same paths as in this repository, optionally inside "gfx".

void hd_textures_init(id<MTLDevice> device, id<MTLCommandQueue> queue);

// Calls the completion with the replacement for a texture: at once if already loaded, later on the main
// thread otherwise. Never called when there is none.
// Surfaces with relief, made from photographs instead of an image for the texture
@interface HdMaterial : NSObject {
@public
    struct HdMaterialPart {
        int mapping; // 0 = like the original, 1 = upright on walls, 2 = projected from all sides
        float size;  // In the world
        float depth; // Part of the size
        float tint[3];
        float round; // How far from an edge the surface already bends towards the next one, or 0
        float gloss; // How much light it reflects, 0 to 1
    } parts[2];
    int mode; // 0 = replaces the original, 1 = is multiplied with it, 2 = parts[0] on what is green and parts[1] elsewhere,
              // 3 = an image like the original with its own relief, 4 = the same with parts cut out
    float metal, rust; // How much it reflects its surroundings, for modes 3 and 4
    bool cool;         // Only what is not red, orange or yellow is metal
    float repeat[2]; // Per repetition of the original, for mapping 0
    __strong id<MTLTexture> colors[2], reliefs[2];
}
@property(nonatomic, readonly) BOOL ready; // Everything is loaded
@end

// Returns the material for the data of an original texture, or nil. Some have another one for when grass grows on them.
HdMaterial *hd_textures_material(const uint8_t *data, size_t size, bool overgrown);

// Returns the material made of a single photo of the texture pack in use, or nil
HdMaterial *hd_textures_photo(const char *name);

void hd_textures_find(const uint8_t *data, size_t size, void (^completion)(id<MTLTexture> texture));

// Which water this is an original texture of, or 0: 1 = most levels, 2 = Jolly Roger Bay, 3 = the unused one
int hd_textures_water(const uint8_t *data, size_t size);

// Whether this is an original texture of the railings in the castle, which have a solid shape if there is a material for it
bool hd_textures_railing(const uint8_t *data, size_t size);

// Whether this is an original texture of metal bars or a chain with nothing in between
bool hd_textures_bars(const uint8_t *data, size_t size);

// Whether this is an original texture of the shadow of a tree
bool hd_textures_tree_shadow(const uint8_t *data, size_t size);

// Whether this is an original texture of short grass (1), flowers (2) or the sides of a flower bed (3)
int hd_textures_lawn(const uint8_t *data, size_t size);

// Runs the completions of what finished loading
void hd_textures_poll(void);

#endif
