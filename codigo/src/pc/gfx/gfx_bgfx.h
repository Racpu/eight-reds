#ifndef GFX_BGFX_H
#define GFX_BGFX_H

#include <stdbool.h>
#include <stdint.h>

#include "gfx_rendering_api.h"

// What the setting called gfx_renderer means. The order is that of the menu.
enum Renderer { RENDERER_DX11, RENDERER_DX12, RENDERER_OPENGL, RENDERER_VULKAN, RENDERER_CLASSIC, NUM_RENDERERS };

#ifdef ENABLE_BGFX
extern struct GfxRenderingAPI gfx_bgfx_api;

// Which one is running. It is not that of the settings when that one failed, or was changed in the menu.
enum Renderer gfx_bgfx_current(void);
void gfx_bgfx_set_classic(void); // gfx_opengl.c draws instead of this one
void gfx_bgfx_present(void);     // Shows the frame
// Of the 3D scene. Returns false if the window is too small to choose.
bool gfx_bgfx_get_scene_size(uint32_t *width, uint32_t *height);
#endif

#endif
