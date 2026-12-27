#ifndef HD_MODELS_H
#define HD_MODELS_H

// Replacement models from folders in ~/Library/Application Support/sm64-port/personagens.
// Each folder holds one DynOS .bin file per model, named after its geo layout: mario_geo.bin

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct GraphNode;

// What display lists of a replacement model have as the address of a texture
struct ModelTexture {
    const uint8_t *file; // PNG data
    uint32_t size;
    const char *name; // In the model. Not terminated.
    int name_length;
};

// Remembers which geo layout or display list (or NULL) the model in a slot of gLoadedGraphNodes was made from
void hd_models_register(int slot, struct GraphNode *node, const void *geoLayout);

// Returns the replacement for a model, or the same when there is none
struct GraphNode *hd_models_resolve(struct GraphNode *node);

// Which enum TreeKind a model is
int hd_models_tree(const struct GraphNode *node);

// Returns the texture if the address is one of a replacement model, or NULL
const struct ModelTexture *hd_models_texture(const void *address);

void hd_models_init(void);

#endif
