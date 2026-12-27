#ifndef GFX_METAL_H
#define GFX_METAL_H

#include "gfx_rendering_api.h"

extern struct GfxRenderingAPI gfx_metal_api;

// Pixels of the 3D scene with the current settings. Returns whether they allow less than those of the window.
bool gfx_metal_get_scene_size(uint32_t *width, uint32_t *height);

#endif
