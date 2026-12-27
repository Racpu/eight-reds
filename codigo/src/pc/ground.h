#ifndef GROUND_H
#define GROUND_H

#include <stddef.h>
#include <stdint.h>

// What the ground of the level is made of, from the textures it is drawn with. The surface types of the
// game aren't enough: the same one is used for grass and for the stones of the bridge next to it.

enum GroundKind { GROUND_UNKNOWN, GROUND_HARD, GROUND_GRASS, GROUND_EARTH, GROUND_SAND, GROUND_SNOW };

enum GroundKind ground_at(float x, float y, float z);

// Of an original texture, in the renderer that knows their names
enum GroundKind ground_of_texture(const uint8_t *data, size_t size);

// Name number i of an original texture, in the renderer that knows them, or NULL
const char *hd_textures_name(const uint8_t *data, size_t size, int i);

#endif
