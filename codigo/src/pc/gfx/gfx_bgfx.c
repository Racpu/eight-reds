// Draws with Metal, DirectX 11, DirectX 12, OpenGL 4.3 or Vulkan, through bgfx (https://github.com/bkaradzic/bgfx)
#ifdef ENABLE_BGFX

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _LANGUAGE_C
#define _LANGUAGE_C
#endif
#include <PR/gbi.h>

#include "SDL.h"
#ifndef __APPLE__
#include "SDL_syswm.h" // With windows.h on Windows
#ifdef _WIN32
#undef near
#undef far
#endif
#endif

#include <bgfx/c99/bgfx.h>

#include "../configfile.h"
#include "../graphics_options.h"
#include "gfx_bgfx.h"
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif

extern bool photo_mode_take_screenshot(char *path, size_t size);
#include "gfx_pc.h"
#ifdef __APPLE__
#include "gfx_bgfx_shaders_mtl.h"
#else
#include "gfx_bgfx_shaders.h"
#endif
#include "gfx_cc.h"
#include "gfx_pc.h"
#include "gfx_sdl.h"
#include "grass.h"
#include "../ground.h"
#include "texture_packs.h"
#include "trees.h"

#define MAX_TEXTURES 4096
#define MAX_PROGRAMS 128
#define STARTING_FILE "motor_a_abrir.txt" // There while a renderer starts. If it stays, that one closed the game.
#define FRAMES_TO_SETTLE 15 // After the window changed its size
#define FRAMES_TO_TRUST 30

// The same for all. What a shader of the game doesn't use is left at zero. The colors were bytes before gfx_pc.c divided them, and
// models have so many corners that their size is most of what a frame costs.
struct Vertex {
    float position[4];
    float tex[2];
    uint8_t fog[4];
    uint8_t inputs[4][4];
};

// What gfx_pc.c adds to each vertex: its position, its smooth normal, and for the whole triangle the normal, the camera, the
// sun and the normals of 4 neighbors. Then the distances to 4 edges and the seams there.
#define SURFACE_FLOATS 36
#define SURFACE_OF_TRIANGLE 21 // From the normal to the last neighbor

// For surfaces with relief. In the order of the attributes in create_resources.
struct MaterialVertex {
    struct Vertex vertex;
    float surface[3], lit; // Lit: 1 if the light of the game is smooth already
    float smooth[4];
    float edges[4];
    float of_triangle[SURFACE_OF_TRIANGLE], seams[4], unused[3];
};

// For the player and treasures. Much smaller, because their models have many triangles.
struct ObjectVertex {
    struct Vertex vertex;
    float surface[3], normal[3]; // In the world
    float own[3];                // The place on this part
};

struct ShaderProgram {
    uint32_t shader_id;
    struct CCFeatures cc;
    float color[4], alpha[4], options[4];
};

struct Texture {
    bgfx_texture_handle_t handle;
    uint32_t sampler;
    bool valid;
    // From the texture pack
    struct HdImage *image;                    // Used instead, or NULL
    struct HdMaterial *material, *overgrown;  // Used instead, or NULL. The other one is for places that are green.
    float average[3];
    int wrap[2];                              // 0 = repeat, 1 = mirror, 2 = clamp
    int water, lawn;                          // Which kind, or 0
    enum GroundKind ground;
    bool railing, tree_shadow, bars;          // The second one: painted on the ground
    bgfx_texture_handle_t bars_map;           // Made when it is needed, for this wrap
    bool has_bars_map;
    int bars_wrap[2];
    float bars_thickest;                      // In pixels of the map
};

static const struct {
    bgfx_renderer_type_t type;
    const char *name;
} sRenderers[NUM_RENDERERS] = {
#if defined(__APPLE__)
    [RENDERER_METAL] = { BGFX_RENDERER_TYPE_METAL, "Metal" },
    [RENDERER_CLASSIC] = { BGFX_RENDERER_TYPE_COUNT, "Old OpenGL" },
#elif defined(__linux__)
    [RENDERER_VULKAN] = { BGFX_RENDERER_TYPE_VULKAN, "Vulkan" },
    [RENDERER_OPENGL] = { BGFX_RENDERER_TYPE_OPENGL, "OpenGL" },
    [RENDERER_CLASSIC] = { BGFX_RENDERER_TYPE_COUNT, "Old OpenGL" },
#else
    [RENDERER_DX11] = { BGFX_RENDERER_TYPE_DIRECT3D11, "DirectX 11" },
    [RENDERER_DX12] = { BGFX_RENDERER_TYPE_DIRECT3D12, "DirectX 12" },
    [RENDERER_OPENGL] = { BGFX_RENDERER_TYPE_OPENGL, "OpenGL" },
    [RENDERER_VULKAN] = { BGFX_RENDERER_TYPE_VULKAN, "Vulkan" },
    [RENDERER_CLASSIC] = { BGFX_RENDERER_TYPE_COUNT, "Old OpenGL" },
#endif
};

static enum Renderer sCurrent;
static bool sHomogeneousDepth;
static uint32_t sWidth, sHeight;
static uint32_t sSceneWidth, sSceneHeight;
static uint32_t sFrame;

static struct ShaderProgram sPrograms[MAX_PROGRAMS];
static int sNumPrograms;
static struct ShaderProgram *sProgram;

static struct Texture sTextures[MAX_TEXTURES]; // [0] is white, for what has no texture
static uint32_t sNumTextures = 1;
static uint32_t sSelected[2];
static int sActiveTile;

static bool sDepthTest, sDepthMask, sDecal, sUseAlpha;
static struct { int x, y, width, height; } sViewport, sScissor;
static int sView;           // The last one that was used
static bool sViewportChanged;
static bool sInScene;       // Until the HUD begins
static float sTime;         // In seconds

static bgfx_vertex_layout_t sLayout, sMaterialLayout, sObjectLayout;
static bgfx_program_handle_t sGameProgram, sDecalProgram, sMaterialProgram;
static bgfx_uniform_handle_t sTexUniforms[2], sColorUniform, sAlphaUniform, sOptionsUniform, sFrameUniform;
static bgfx_uniform_handle_t sMaterialTextures[6], sPartsUniform, sMaterialUniform, sRipplesUniform;

static int sDrawScissor[4]; // Inside the window, from the upper left corner
static float sGrassPlace[4]; // Of the object: x and z, then the cosine and sine of its turn

/* What bgfx asks of us */

static void on_fatal(bgfx_callback_interface_t *self, const char *file, uint16_t line, bgfx_fatal_t code, const char *text) {
    (void) self;
    fprintf(stderr, "bgfx: %s (%d, %s:%u)\n", text, code, file, line);
    if (code == BGFX_FATAL_DEBUG_CHECK || code == BGFX_FATAL_UNABLE_TO_INITIALIZE) {
        return; // bgfx_init says that it failed
    }
    char message[512];
    snprintf(message, sizeof(message), "The %s engine stopped: %s\nOpen the game again, or choose another engine in Graphics.", sRenderers[sCurrent].name, text);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Eight Reds", message, NULL);
    _Exit(1);
}
static void on_trace(bgfx_callback_interface_t *self, const char *file, uint16_t line, const char *format, va_list args) {
    (void) self, (void) file, (void) line, (void) format, (void) args;
}
static void on_profiler_begin(bgfx_callback_interface_t *self, const char *name, uint32_t color, const char *file, uint16_t line) {
    (void) self, (void) name, (void) color, (void) file, (void) line;
}
static void on_profiler_end(bgfx_callback_interface_t *self) {
    (void) self;
}
static uint32_t on_cache_read_size(bgfx_callback_interface_t *self, uint64_t id) {
    (void) self, (void) id;
    return 0;
}
static bool on_cache_read(bgfx_callback_interface_t *self, uint64_t id, void *data, uint32_t size) {
    (void) self, (void) id, (void) data, (void) size;
    return false;
}
static void on_cache_write(bgfx_callback_interface_t *self, uint64_t id, const void *data, uint32_t size) {
    (void) self, (void) id, (void) data, (void) size;
}
static void png_put_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t) (v >> 24);
    p[1] = (uint8_t) (v >> 16);
    p[2] = (uint8_t) (v >> 8);
    p[3] = (uint8_t) v;
}

static uint32_t png_crc32(uint32_t crc, const uint8_t *buf, size_t len) {
    crc ^= 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= buf[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

static void png_write_chunk(FILE *f, const char type[4], const uint8_t *data, uint32_t len) {
    uint8_t head[8], tail[4];
    png_put_be32(head, len);
    memcpy(head + 4, type, 4);
    fwrite(head, 1, 8, f);
    if (len > 0) {
        fwrite(data, 1, len, f);
    }
    uint32_t crc = png_crc32(0, head + 4, 4);
    if (len > 0) {
        crc = png_crc32(crc, data, len);
    }
    png_put_be32(tail, crc);
    fwrite(tail, 1, 4, f);
}

static void on_screen_shot(bgfx_callback_interface_t *self, const char *path, uint32_t width, uint32_t height, uint32_t pitch,
                           bgfx_texture_format_t format, const void *data, uint32_t size, bool yflip) {
    (void) self, (void) size;
    if (path == NULL || data == NULL || width == 0 || height == 0) {
        return;
    }
#ifdef _WIN32
    _mkdir("screenshots");
#else
    mkdir("screenshots", 0755);
#endif
    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        return;
    }
    static const uint8_t sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    fwrite(sig, 1, 8, f);
    uint8_t ihdr[13];
    png_put_be32(ihdr, width);
    png_put_be32(ihdr + 4, height);
    ihdr[8] = 8; // 8-bit RGB
    ihdr[9] = 2; // Truecolor RGB
    ihdr[10] = ihdr[11] = ihdr[12] = 0;
    png_write_chunk(f, "IHDR", ihdr, 13);

    const bool bgra = format == BGFX_TEXTURE_FORMAT_BGRA8;
    const size_t row_bytes = (size_t) width * 3 + 1;
    const size_t raw_size = row_bytes * (size_t) height;
    const size_t num_blocks = (raw_size + 65534) / 65535;
    const size_t zlib_size = 2 + raw_size + num_blocks * 5 + 4;
    uint8_t *zbuf = malloc(zlib_size);
    uint8_t *row = malloc(row_bytes);
    if (zbuf != NULL && row != NULL) {
        size_t pos = 0, block_rem = 0, raw_rem = raw_size;
        uint32_t s1 = 1, s2 = 0;
        zbuf[pos++] = 0x78;
        zbuf[pos++] = 0x01;
        for (uint32_t y = 0; y < height; y++) {
            uint32_t sy = yflip ? (height - 1 - y) : y;
            const uint8_t *src = (const uint8_t *) data + (size_t) sy * pitch;
            row[0] = 0; // Filter None
            for (uint32_t x = 0; x < width; x++) {
                row[1 + x * 3 + 0] = src[x * 4 + (bgra ? 2 : 0)];
                row[1 + x * 3 + 1] = src[x * 4 + 1];
                row[1 + x * 3 + 2] = src[x * 4 + (bgra ? 0 : 2)];
            }
            size_t off = 0;
            while (off < row_bytes) {
                if (block_rem == 0) {
                    size_t blk = raw_rem > 65535 ? 65535 : raw_rem;
                    zbuf[pos++] = (raw_rem <= 65535) ? 0x01 : 0x00;
                    zbuf[pos++] = (uint8_t) (blk & 0xFF);
                    zbuf[pos++] = (uint8_t) ((blk >> 8) & 0xFF);
                    zbuf[pos++] = (uint8_t) ((~blk) & 0xFF);
                    zbuf[pos++] = (uint8_t) (((~blk) >> 8) & 0xFF);
                    block_rem = blk;
                }
                size_t chunk = row_bytes - off;
                if (chunk > block_rem) {
                    chunk = block_rem;
                }
                memcpy(zbuf + pos, row + off, chunk);
                for (size_t k = 0; k < chunk; k++) {
                    s1 = (s1 + row[off + k]) % 65521u;
                    s2 = (s2 + s1) % 65521u;
                }
                pos += chunk;
                off += chunk;
                block_rem -= chunk;
                raw_rem -= chunk;
            }
        }
        png_put_be32(zbuf + pos, (s2 << 16) | s1);
        pos += 4;
        png_write_chunk(f, "IDAT", zbuf, (uint32_t) pos);
    }
    free(row);
    free(zbuf);
    png_write_chunk(f, "IEND", NULL, 0);
    fclose(f);
}
static void on_capture_begin(bgfx_callback_interface_t *self, uint32_t width, uint32_t height, uint32_t pitch, bgfx_texture_format_t format, bool yflip) {
    (void) self, (void) width, (void) height, (void) pitch, (void) format, (void) yflip;
}
static void on_capture_end(bgfx_callback_interface_t *self) {
    (void) self;
}
static void on_capture_frame(bgfx_callback_interface_t *self, const void *data, uint32_t size) {
    (void) self, (void) data, (void) size;
}
static void on_parallel_for(bgfx_callback_interface_t *self, uint32_t num, uint32_t grain, bgfx_job_fn_t fn, void *data);

static const bgfx_callback_vtbl_t sCallbackFunctions = {
    .fatal = on_fatal,
    .trace_vargs = on_trace,
    .profiler_begin = on_profiler_begin,
    .profiler_begin_literal = on_profiler_begin,
    .profiler_end = on_profiler_end,
    .cache_read_size = on_cache_read_size,
    .cache_read = on_cache_read,
    .cache_write = on_cache_write,
    .screen_shot = on_screen_shot,
    .capture_begin = on_capture_begin,
    .capture_end = on_capture_end,
    .capture_frame = on_capture_frame,
    .parallel_for = on_parallel_for,
};
static bgfx_callback_interface_t sCallback = { &sCallbackFunctions };

/* Start */

static uint32_t sResetToggle; // Changes nothing in Vulkan, but without a difference bgfx ignores a reset

static bool sSmoothHud; // The window has 4 samples for each pixel, for the edges of the models next to the numbers

static bool wants_smooth_hud(void) {
    return configAntialiasing >= 2 && configHudModels;
}

static uint32_t reset_flags(void) {
    return (sSmoothHud ? BGFX_RESET_MSAA_X4 : 0) | BGFX_RESET_VSYNC | BGFX_RESET_MAXANISOTROPY | sResetToggle;
}

static bgfx_native_window_handle_type_t sWindowType = BGFX_NATIVE_WINDOW_HANDLE_TYPE_DEFAULT;

static bgfx_swap_chain_t swap_chain(const bgfx_swap_chain_t *defaults) {
    static bgfx_swap_chain_t chain;
    if (defaults != NULL) {
        chain = *defaults;
#if defined(__APPLE__)
        chain.nwh = gfx_sdl_get_metal_layer();
#else
        SDL_SysWMinfo info;
        SDL_VERSION(&info.version);
        if (SDL_GetWindowWMInfo(gfx_sdl_get_window(), &info)) {
#if defined(_WIN32)
            chain.nwh = info.info.win.window;
#elif defined(__linux__)
#ifdef SDL_VIDEO_DRIVER_WAYLAND
            if (info.subsystem == SDL_SYSWM_WAYLAND) {
                chain.ndt = info.info.wl.display;
                chain.nwh = info.info.wl.surface;
                sWindowType = BGFX_NATIVE_WINDOW_HANDLE_TYPE_WAYLAND;
            } else
#endif
#ifdef SDL_VIDEO_DRIVER_X11
            if (info.subsystem == SDL_SYSWM_X11) {
                chain.ndt = info.info.x11.display;
                chain.nwh = (void *) (uintptr_t) info.info.x11.window;
                sWindowType = BGFX_NATIVE_WINDOW_HANDLE_TYPE_DEFAULT;
            }
#endif
#endif
        }
#endif
    }
    chain.width = sWidth;
    chain.height = sHeight;
    chain.flags = (chain.flags & ~BGFX_SWAP_CHAIN_MSAA_MASK) | (sSmoothHud ? BGFX_SWAP_CHAIN_MSAA_X4 : 0);
    return chain;
}

// The one that was starting when the game closed by itself, or -1
static int failed_before(void) {
    int renderer = -1;
    FILE *file = fopen(STARTING_FILE, "r");
    if (file != NULL) {
        if (fscanf(file, "%d", &renderer) != 1) {
            renderer = -1;
        }
        fclose(file);
    }
    return renderer;
}

static bool start_renderer(enum Renderer renderer) {
    FILE *file = fopen(STARTING_FILE, "w");
    if (file != NULL) {
        fprintf(file, "%d\n", renderer);
        fclose(file);
    }

    bgfx_init_t init;
    bgfx_init_ctor(&init);
    init.type = sRenderers[renderer].type;
    init.fallback = false;
    init.callback = &sCallback;
    sSmoothHud = wants_smooth_hud();
    init.reset = reset_flags();
    init.swapChain = swap_chain(&init.swapChain);
    init.platformData.type = sWindowType;
    init.limits.minTransientVbSize = 32 << 20;
    sCurrent = renderer;
    bgfx_render_frame(-1); // Before bgfx_init: everything stays in this thread
    if (!bgfx_init(&init)) {
        return false;
    }
    if (bgfx_get_renderer_type() != init.type) {
        bgfx_shutdown();
        return false;
    }
    return true;
}

#if defined(__APPLE__)
#define SHADER(name) ((void) renderer, bgfx_copy(name##_mtl, sizeof(name##_mtl)))
#elif defined(__linux__)
#define SHADER(name) (sRenderers[renderer].type == BGFX_RENDERER_TYPE_VULKAN ? bgfx_copy(name##_spv, sizeof(name##_spv)) \
                      : bgfx_copy(name##_glsl, sizeof(name##_glsl)))
#else
#define SHADER(name) (sRenderers[renderer].type == BGFX_RENDERER_TYPE_VULKAN ? bgfx_copy(name##_spv, sizeof(name##_spv)) \
                      : sRenderers[renderer].type == BGFX_RENDERER_TYPE_OPENGL ? bgfx_copy(name##_glsl, sizeof(name##_glsl)) \
                      : bgfx_copy(name##_dxbc, sizeof(name##_dxbc)))
#endif

static int clamp(int value, int low, int high) {
    return value < low ? low : value > high ? high : value;
}

#define WRAP_FLAGS (BGFX_SAMPLER_U_MASK | BGFX_SAMPLER_V_MASK)

static uint32_t hd_filter_flags(void) {
    const unsigned int filter = sInScene && configFilter < 5 ? configFilter : 3;
    if (filter == 0) {
        return BGFX_SAMPLER_MAG_POINT;
    }
    return filter >= 2 ? (BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC) : 0;
}

static uint32_t texture_sampler_flags(const struct Texture *texture) {
    if (sInScene && configFilter == 0) {
        return (texture->sampler & WRAP_FLAGS) | BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT | BGFX_SAMPLER_MIP_POINT;
    }
    return texture->sampler;
}

static bool scale_scene_size(uint32_t *width, uint32_t *height) {
    static const float scales[] = { 1.0f, 0.75f, 0.6f, 0.5f };
    if (*height > 1000) {
        const float scale = scales[configResolution <= 3 ? configResolution : 1];
        *width = (uint32_t) lroundf(*width * scale);
        *height = (uint32_t) lroundf(*height * scale);
        if (*width < 1) {
            *width = 1;
        }
        if (*height < 1) {
            *height = 1;
        }
        return true;
    }
    return false;
}

bool gfx_bgfx_get_scene_size(uint32_t *width, uint32_t *height) {
    gfx_sdl.get_dimensions(width, height);
    return scale_scene_size(width, height);
}

#define SMOOTH_FILTER hd_filter_flags()

#include "gfx_bgfx_scene.h"

// Makes sure that there is a view for what is drawn next. Returns false when nothing of it could be seen.
static bool prepare_view(void) {
    const uint32_t target_w = sInScene ? sSceneWidth : sWidth;
    const uint32_t target_h = sInScene ? sSceneHeight : sHeight;
    const float sx = sWidth > 0 ? (float) target_w / sWidth : 1.0f;
    const float sy = sHeight > 0 ? (float) target_h / sHeight : 1.0f;
    const int sc_x = (int) lroundf(sScissor.x * sx), sc_y = (int) lroundf(sScissor.y * sy);
    const int sc_w = (int) lroundf(sScissor.width * sx), sc_h = (int) lroundf(sScissor.height * sy);
    // From the lower left corner to the upper left one
    const int left = clamp(sc_x, 0, target_w), right = clamp(sc_x + sc_w, 0, target_w);
    const int top = clamp((int) target_h - sc_y - sc_h, 0, target_h), bottom = clamp((int) target_h - sc_y, 0, target_h);
    if (left >= right || top >= bottom || sViewport.width <= 0 || sViewport.height <= 0) {
        return false;
    }
    const int scissor[4] = { left, top, right - left, bottom - top };
    memcpy(sDrawScissor, scissor, sizeof(scissor));
    if (sViewportChanged) {
        const int vp_x = (int) lroundf(sViewport.x * sx), vp_y = (int) lroundf(sViewport.y * sy);
        const int vp_w = (int) lroundf(sViewport.width * sx), vp_h = (int) lroundf(sViewport.height * sy);
        next_view(current_buffer(), vp_x, (int) target_h - vp_y - vp_h, vp_w, vp_h, BGFX_CLEAR_NONE, 0);
        sViewportChanged = false;
    }
    return true;
}

static void read_color(const float *in, uint8_t *out, int count) {
    for (int i = 0; i < count; i++) {
        const float value = in[i] * 255.0f + 0.5f;
        out[i] = value <= 0.0f ? 0 : value >= 255.0f ? 255 : (uint8_t) value;
    }
}

// What a shader of the game gets from the list of gfx_pc.c. Returns where the rest of the vertex begins.
static const float *read_vertex(const float *in, struct Vertex *out) {
    const struct CCFeatures *cc = &sProgram->cc;
    const int input_size = cc->opt_alpha ? 4 : 3;
    memcpy(out->position, in, sizeof(out->position));
    in += 4;
    if (cc->used_textures[0] || cc->used_textures[1]) {
        memcpy(out->tex, in, sizeof(out->tex));
        in += 2;
    }
    if (cc->opt_fog) {
        read_color(in, out->fog, 4);
        in += 4;
    }
    for (int j = 0; j < cc->num_inputs; j++) {
        out->inputs[j][3] = 255;
        read_color(in, out->inputs[j], input_size);
        in += input_size;
    }
    return in;
}

#include "gfx_bgfx_plants.h"
#include "gfx_bgfx_vista.h"
#include "gfx_bgfx_sky.h"
#include "gfx_bgfx_effects.h"
#include "gfx_bgfx_particles.h"
#include "gfx_bgfx_objects.h"
#include "gfx_bgfx_portal.h"

static void set_textures(void);
static void set_material(const struct HdMaterial *material);
#include "gfx_bgfx_bars.h"

static void create_resources(enum Renderer renderer) {
    static const uint8_t white[4] = { 255, 255, 255, 255 };

    static const bgfx_attrib_t surface[10] = {
        BGFX_ATTRIB_TEXCOORD6, BGFX_ATTRIB_TEXCOORD7, BGFX_ATTRIB_NORMAL, BGFX_ATTRIB_TANGENT, BGFX_ATTRIB_BITANGENT,
        BGFX_ATTRIB_COLOR0, BGFX_ATTRIB_COLOR1, BGFX_ATTRIB_COLOR2, BGFX_ATTRIB_COLOR3, BGFX_ATTRIB_WEIGHT,
    };
    static const char *const names[6] = { "s_color0", "s_relief0", "s_color1", "s_relief1", "s_height0", "s_height1" };

    for (int i = 0; i < 3; i++) {
        bgfx_vertex_layout_t *layout = i == 0 ? &sLayout : i == 1 ? &sMaterialLayout : &sObjectLayout;
        bgfx_vertex_layout_begin(layout, bgfx_get_renderer_type());
        bgfx_vertex_layout_add(layout, BGFX_ATTRIB_POSITION, 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
        bgfx_vertex_layout_add(layout, BGFX_ATTRIB_TEXCOORD0, 2, BGFX_ATTRIB_TYPE_FLOAT, false, false);
        for (int j = 0; j < 5; j++) {
            bgfx_vertex_layout_add(layout, BGFX_ATTRIB_TEXCOORD1 + j, 4, BGFX_ATTRIB_TYPE_UINT8, true, false);
        }
        for (int j = 0; j < 10 && i == 1; j++) {
            bgfx_vertex_layout_add(layout, surface[j], 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
        }
        for (int j = 0; j < 3 && i == 2; j++) {
            bgfx_vertex_layout_add(layout, surface[j], 3, BGFX_ATTRIB_TYPE_FLOAT, false, false);
        }
        bgfx_vertex_layout_end(layout);
    }

    sGameProgram = bgfx_create_program(bgfx_create_shader(SHADER(vs_game)), bgfx_create_shader(SHADER(fs_game)), true);
    sDecalProgram = bgfx_create_program(bgfx_create_shader(SHADER(vs_game)), bgfx_create_shader(SHADER(fs_game_decal)), true);
    sMaterialProgram = bgfx_create_program(bgfx_create_shader(SHADER(vs_material)), bgfx_create_shader(SHADER(fs_material)), true);
    for (int i = 0; i < 6; i++) {
        sMaterialTextures[i] = bgfx_create_uniform(names[i], BGFX_UNIFORM_TYPE_SAMPLER, 1);
    }
    sPartsUniform = bgfx_create_uniform("u_parts", BGFX_UNIFORM_TYPE_VEC4, 4);
    sMaterialUniform = bgfx_create_uniform("u_material", BGFX_UNIFORM_TYPE_VEC4, 7);
    sRipplesUniform = bgfx_create_uniform("u_ripples", BGFX_UNIFORM_TYPE_VEC4, MAX_PUDDLE_RIPPLES);
    sTexUniforms[0] = bgfx_create_uniform("s_tex0", BGFX_UNIFORM_TYPE_SAMPLER, 1);
    sTexUniforms[1] = bgfx_create_uniform("s_tex1", BGFX_UNIFORM_TYPE_SAMPLER, 1);
    sColorUniform = bgfx_create_uniform("u_color", BGFX_UNIFORM_TYPE_VEC4, 1);
    sAlphaUniform = bgfx_create_uniform("u_alpha", BGFX_UNIFORM_TYPE_VEC4, 1);
    sOptionsUniform = bgfx_create_uniform("u_options", BGFX_UNIFORM_TYPE_VEC4, 1);
    sFrameUniform = bgfx_create_uniform("u_frame", BGFX_UNIFORM_TYPE_VEC4, 1);

    sTextures[0].handle = bgfx_create_texture_2d(1, 1, false, 1, BGFX_TEXTURE_FORMAT_RGBA8, 0, bgfx_copy(white, sizeof(white)), 0);
    sTextures[0].valid = true;
    init_scene(renderer);
    init_grass(renderer);
    init_railings(renderer);
    init_trees(renderer);
    init_vista(renderer);
    init_sky(renderer);
    init_effects(renderer);
    init_particles(renderer);
    init_objects(renderer);
    init_portal(renderer);
    init_bars(renderer);
}

static void gfx_bgfx_init(void) {
    const int failed = failed_before();
    const enum Renderer wanted = configRenderer < RENDERER_CLASSIC ? configRenderer : 0;

    gfx_sdl.get_dimensions(&sWidth, &sHeight);

    // The chosen one, and then the others
    bool started = (int) wanted != failed && start_renderer(wanted);
    for (int i = 0; i < RENDERER_CLASSIC && !started; i++) {
        started = i != (int) wanted && i != failed && start_renderer(i);
    }
    if (!started) {
        remove(STARTING_FILE);
        configRenderer = RENDERER_CLASSIC;
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Eight Reds", "None of the graphics engines could start.\nOpen the game again: it will use the old OpenGL.", NULL);
        exit(1); // This saves the settings
    }
    if (sCurrent != configRenderer) {
        fprintf(stderr, "%s failed. Using %s\n", sRenderers[wanted].name, sRenderers[sCurrent].name);
        configRenderer = sCurrent;
    }
    sHomogeneousDepth = bgfx_get_caps()->homogeneousDepth;
    create_resources(sCurrent);
    hd_textures_init();

    char title[64];
    snprintf(title, sizeof(title), "Eight Reds (%s)", sRenderers[sCurrent].name);
    SDL_SetWindowTitle(gfx_sdl_get_window(), title);
}

enum Renderer gfx_bgfx_current(void) {
    return sCurrent;
}

void gfx_bgfx_set_classic(void) {
    sCurrent = RENDERER_CLASSIC;
}

/* Shaders */

static bool gfx_bgfx_z_is_from_0_to_1(void) {
    return !sHomogeneousDepth;
}

static void gfx_bgfx_unload_shader(struct ShaderProgram *old_prg) {
    (void) old_prg;
}

static void gfx_bgfx_load_shader(struct ShaderProgram *new_prg) {
    sProgram = new_prg;
}

static struct ShaderProgram *gfx_bgfx_create_and_load_new_shader(uint32_t shader_id) {
    if (sNumPrograms == MAX_PROGRAMS) {
        abort();
    }
    struct ShaderProgram *prg = &sPrograms[sNumPrograms++];
    prg->shader_id = shader_id;
    gfx_cc_get_features(shader_id, &prg->cc);
    for (int i = 0; i < 4; i++) {
        prg->color[i] = prg->cc.c[0][i];
        prg->alpha[i] = prg->cc.c[1][i];
    }
    prg->options[0] = prg->cc.opt_alpha;
    prg->options[1] = prg->cc.opt_fog;
    prg->options[2] = prg->cc.opt_texture_edge;
    prg->options[3] = prg->cc.opt_noise;
    sProgram = prg;
    return prg;
}

static struct ShaderProgram *gfx_bgfx_lookup_shader(uint32_t shader_id) {
    for (int i = 0; i < sNumPrograms; i++) {
        if (sPrograms[i].shader_id == shader_id) {
            return &sPrograms[i];
        }
    }
    return NULL;
}

static void gfx_bgfx_shader_get_info(struct ShaderProgram *prg, uint8_t *num_inputs, bool used_textures[2]) {
    *num_inputs = prg->cc.num_inputs;
    used_textures[0] = prg->cc.used_textures[0];
    used_textures[1] = prg->cc.used_textures[1];
}

/* Textures */

static uint32_t gfx_bgfx_new_texture(void) {
    if (sNumTextures == MAX_TEXTURES) {
        abort();
    }
    return sNumTextures++;
}

static void gfx_bgfx_select_texture(int tile, uint32_t texture_id) {
    sActiveTile = tile;
    sSelected[tile] = texture_id;
}

static void gfx_bgfx_upload_texture(const uint8_t *rgba32_buf, int width, int height) {
    struct Texture *texture = &sTextures[sSelected[sActiveTile]];

    // Always a new one: changing it would also change what this frame has already drawn with it.
    // bgfx only destroys the old one after the frame.
    if (texture->valid) {
        bgfx_destroy_texture(texture->handle);
    }
    texture->handle = bgfx_create_texture_2d(width, height, false, 1, BGFX_TEXTURE_FORMAT_RGBA8, 0, bgfx_copy(rgba32_buf, 4 * width * height), 0);
    texture->valid = true;
    texture->image = NULL;
    texture->material = texture->overgrown = NULL;
    texture->water = texture->lawn = 0;
    texture->railing = texture->tree_shadow = texture->bars = false;
    if (texture->has_bars_map) {
        bgfx_destroy_texture(texture->bars_map);
    }
    texture->has_bars_map = false;
    if (width * height <= 64 * 64) {
        unsigned int sum[3] = { 0, 0, 0 };
        for (int i = 0; i < 4 * width * height; i++) {
            if (i % 4 < 3) {
                sum[i % 4] += rgba32_buf[i];
            }
        }
        for (int i = 0; i < 3; i++) {
            texture->average[i] = sum[i] / (255.0f * width * height);
        }
    }
}

// Right after the upload of the original texture
static void gfx_bgfx_set_texture_source(int tile, const uint8_t *data, size_t size) {
    struct Texture *texture = &sTextures[sSelected[tile]];

    texture->material = hd_textures_material(data, size, false);
    texture->overgrown = hd_textures_material(data, size, true);
    texture->water = hd_textures_water(data, size);
    texture->lawn = hd_textures_lawn(data, size);
    texture->ground = ground_of_texture(data, size);
    texture->railing = hd_textures_railing(data, size);
    texture->bars = hd_textures_bars(data, size);
    texture->tree_shadow = hd_textures_tree_shadow(data, size);
    if (texture->material == NULL || texture->material->mode >= 3) {
        texture->image = hd_textures_find(data, size);
        if (texture->image != NULL) {
            hd_image_ready(texture->image); // Starts to load it
        }
    }
}

static bool gfx_bgfx_texture_reload_needed(void) {
    static char current[TEXTURE_PACK_NAME_SIZE];
    const bool changed = strcmp(current, configTexturePack) != 0;
    snprintf(current, sizeof(current), "%s", configTexturePack);
    return changed;
}

static bool gfx_bgfx_seam_color(uint32_t texture_id, float color[3]) {
    const struct Texture *t = &sTextures[texture_id];
    // Photos of ground, rock and walls. Not roofs, wood, marble or images, which end where something else begins.
    if (t->material == NULL || t->material->mode > 2 || t->material->parts[0].mapping == 0 || t->material->parts[0].gloss > 0.0f) {
        return false;
    }
    memcpy(color, t->average, sizeof(t->average));
    return true;
}

static uint32_t wrap_mode(uint32_t val, uint32_t clamp, uint32_t mirror) {
    return val & G_TX_CLAMP ? clamp : val & G_TX_MIRROR ? mirror : 0;
}

static void gfx_bgfx_set_sampler_parameters(int tile, bool linear_filter, uint32_t cms, uint32_t cmt) {
    struct Texture *texture = &sTextures[sSelected[tile]];
    texture->wrap[0] = wrap_mode(cms, 2, 1);
    texture->wrap[1] = wrap_mode(cmt, 2, 1);
    texture->sampler = wrap_mode(cms, BGFX_SAMPLER_U_CLAMP, BGFX_SAMPLER_U_MIRROR) | wrap_mode(cmt, BGFX_SAMPLER_V_CLAMP, BGFX_SAMPLER_V_MIRROR)
        | (linear_filter ? 0 : BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT) | BGFX_SAMPLER_MIP_POINT;
}

/* State */

static void gfx_bgfx_set_depth_test(bool depth_test) {
    sDepthTest = depth_test;
}

static void gfx_bgfx_set_depth_mask(bool z_upd) {
    sDepthMask = z_upd;
}

static void gfx_bgfx_set_zmode_decal(bool zmode_decal) {
    sDecal = zmode_decal;
}

static void gfx_bgfx_set_viewport(int x, int y, int width, int height) {
    if (sViewport.x != x || sViewport.y != y || sViewport.width != width || sViewport.height != height) {
        sViewport.x = x;
        sViewport.y = y;
        sViewport.width = width;
        sViewport.height = height;
        sViewportChanged = true;
    }
}

static void gfx_bgfx_set_scissor(int x, int y, int width, int height) {
    sScissor.x = x;
    sScissor.y = y;
    sScissor.width = width;
    sScissor.height = height;
}

static void gfx_bgfx_set_use_alpha(bool use_alpha) {
    sUseAlpha = use_alpha;
}

/* Drawing */

// Whether the first corner of what is drawn has a green color
static bool is_green(const float *vertex) {
    const float *color = vertex + (sProgram->cc.opt_fog ? 10 : 6);
    return sProgram->cc.num_inputs > 0 && color[1] > color[0] * 1.15f && color[1] > color[2] * 1.15f;
}

// The material that a surface is drawn with now, or NULL
static struct HdMaterial *current_material(const float *vertices) {
    const struct Texture *texture = &sTextures[sSelected[0]];
    if (!sProgram->cc.used_textures[0] || !sInScene || !gSceneEffects.valid) {
        return NULL;
    }
    struct HdMaterial *material = texture->material;
    // What a railing has instead is for its solid shape
    const bool overgrown = texture->overgrown != NULL && !texture->railing && (texture->lawn != 0 ? configGrass != 0 : is_green(vertices));
    if (material != NULL && overgrown && hd_material_ready(texture->overgrown)) {
        material = texture->overgrown;
    }
    return material != NULL && hd_material_ready(material) ? material : NULL;
}

static void set_material(const struct HdMaterial *material) {
    static const float strengths[] = { 0.0f, 1.0f, 1.4f };
    const struct Texture *texture = &sTextures[sSelected[0]];
    struct HdMaterial *wear = material->metal > 0.0f ? hd_textures_photo("metal") : NULL;
    const struct HdImage *images[4];
    float parts[4][4], values[7][4] = { { 0 } };

    if (wear != NULL && !hd_material_ready(wear)) {
        wear = NULL;
    }
    for (int i = 0; i < 2; i++) {
        const struct HdMaterialPart *part = &material->parts[i];
        const int source = material->mode == 2 ? i : 0;
        memcpy(parts[2 * i], part->tint, sizeof(part->tint));
        parts[2 * i][3] = part->size;
        parts[2 * i + 1][0] = part->depth;
        parts[2 * i + 1][1] = part->mapping;
        parts[2 * i + 1][2] = part->round;
        parts[2 * i + 1][3] = part->gloss;
        images[2 * i] = i == 1 && wear != NULL ? wear->colors[0] : material->colors[source];
        images[2 * i + 1] = i == 1 && wear != NULL ? wear->reliefs[0] : material->reliefs[source];
        values[3][i] = images[2 * i]->mips;
    }
    values[0][0] = material->repeat[0];
    values[0][1] = material->repeat[1];
    values[0][2] = material->mode;
    values[0][3] = strengths[configRelief <= 2 ? configRelief : 1];
    values[1][0] = gSceneEffects.wetness;
    values[1][1] = sTime;
    if (wear != NULL) {
        values[1][2] = material->metal;
        values[1][3] = material->rust;
        values[2][0] = material->cool;
    }
    if (material->mode >= 3) {
        values[2][1] = texture->wrap[0];
        values[2][2] = texture->wrap[1];
    }
    float world_up[3];
    gfx_pc_world_up(world_up);
    const bool is_object = gfx_pc_is_object();
    const bool wood_planks = material->colors[0] != NULL && strstr(material->colors[0]->path, "planks") != NULL;
    values[2][3] = world_up[0];
    values[3][2] = world_up[1];
    values[3][3] = world_up[2];
    // Moving objects (like tilting wooden bridges) and slatted wooden planks do not hold standing puddles,
    // though they still receive wet sheen and downhill water runoff when tilted or rained on.
    if (gSceneEffects.open_sky) {
        mirrored_sky(values[5]);
    }
    const bool is_snow_surface = (texture->ground == GROUND_SNOW || texture->lawn == 5);
    if (is_snow_surface) {
        values[5][3] = gSceneEffects.snow > 0.0f ? gSceneEffects.snow : 0.85f;
    } else if (gSceneEffects.open_sky && gSceneEffects.snow > 0.0f && material->mode != 4) {
        // Negative flag tells material.sh this non-snow cliff/roof sits in a snow level (natural snow dusting on ledges!)
        values[5][3] = -gSceneEffects.snow;
    }
    if (gSceneEffects.open_sky && material->mode != 4 && sScene.caster == 0) {
        const bool soil = texture->ground == GROUND_GRASS || texture->ground == GROUND_EARTH
                          || (texture->ground == GROUND_UNKNOWN && material == texture->overgrown);
        float flat_obj = fminf(fmaxf((world_up[1] - 0.986f) / 0.010f, 0.0f), 1.0f);
        bool allow_pools = !is_object && !wood_planks;
        values[4][0] = allow_pools ? gSceneEffects.puddles * flat_obj : 0.0f;
        values[4][1] = allow_pools && soil ? gSceneEffects.mud * flat_obj : 0.0f;
        values[4][2] = gSceneEffects.chosen_pools;
        values[4][3] = gSceneEffects.puddles;
        if (values[4][0] > 0.0f || values[4][1] > 0.0f || values[4][3] > 0.0f || gSceneEffects.wetness > 0.0f) {
            for (int i = 0; i < 2; i++) {
                values[6][i] = gSceneEffects.camera[2 * i];
                values[6][2 + i] = gSceneEffects.day.light_from[2 * i];
            }
            set_pools();
        }
    }
    {
        float ripples[MAX_PUDDLE_RIPPLES][4] = { { 0 } };
        const float back = gSceneEffects.particles.halfway ? (0.5f / 30.0f) : 0.0f;
        for (int i = 0; i < MAX_PUDDLE_RIPPLES; i++) {
            const struct PuddleRipple *r = &gSceneEffects.puddle_ripples[i];
            if (r->strength > 0.0f && r->age > 0.0f) {
                ripples[i][0] = r->x;
                ripples[i][1] = r->z;
                ripples[i][2] = fmaxf(r->age - back, 0.001f);
                ripples[i][3] = r->strength;
            }
        }
        bgfx_set_uniform(sRipplesUniform, ripples, MAX_PUDDLE_RIPPLES);
    }
    bgfx_set_uniform(sPartsUniform, parts, 4);
    bgfx_set_uniform(sMaterialUniform, values, 7);
    for (int i = 0; i < 4; i++) {
        bgfx_set_texture(2 + i, sMaterialTextures[i], images[i]->handle, SMOOTH_FILTER);
    }
    bgfx_set_texture(6, sMaterialTextures[4], images[1]->handle, 0);
    bgfx_set_texture(7, sMaterialTextures[5], images[3]->handle, 0);
}

// And what else the combiner of the N64 needs, for the next thing that is drawn
static void set_textures(void) {
    const struct CCFeatures *cc = &sProgram->cc;
    const float frame[4] = { sFrame, sInScene && sHeight > 0 ? sViewport.height * (float) sSceneHeight / sHeight : sViewport.height, 0, 0 };
    for (int i = 0; i < 2; i++) {
        const struct Texture *texture = &sTextures[cc->used_textures[i] ? sSelected[i] : 0];
        if (!texture->valid) {
            texture = &sTextures[0];
        }
        if (texture->image != NULL && hd_image_ready(texture->image)) {
            bgfx_set_texture(i, sTexUniforms[i], texture->image->handle, (texture->sampler & WRAP_FLAGS) | SMOOTH_FILTER);
        } else {
            bgfx_set_texture(i, sTexUniforms[i], texture->handle, texture_sampler_flags(texture));
        }
    }
    bgfx_set_uniform(sColorUniform, sProgram->color, 1);
    bgfx_set_uniform(sAlphaUniform, sProgram->alpha, 1);
    bgfx_set_uniform(sOptionsUniform, sProgram->options, 1);
    bgfx_set_uniform(sFrameUniform, frame, 1);
}

// Brings triangles that lie on another surface a little closer. Like glPolygonOffset(-2, -2), for the shader of materials,
// which would be slow if it changed the depth itself.
static void lift_triangle(float *a, float *b, float *c) {
    // Depth is x * slope[0] + y * slope[1] + a constant on the whole triangle, also when a corner is behind the camera
    const double ax = a[0], ay = a[1], aw = a[3], bx = b[0], by = b[1], bw = b[3], cx = c[0], cy = c[1], cw = c[3];
    const double det = ax * (by * cw - bw * cy) - ay * (bx * cw - bw * cx) + aw * (bx * cy - by * cx);
    float offset = 0.0f;
    if (det > 1e-12 || det < -1e-12) {
        const double x = (a[2] * (by * cw - bw * cy) - ay * (b[2] * cw - bw * c[2]) + aw * (b[2] * cy - by * c[2])) / det;
        const double y = (ax * (b[2] * cw - bw * c[2]) - a[2] * (bx * cw - bw * cx) + aw * (bx * c[2] - b[2] * cx)) / det;
        const double vw = sInScene && sWidth > 0 ? sViewport.width * (double) sSceneWidth / sWidth : sViewport.width;
        const double vh = sInScene && sHeight > 0 ? sViewport.height * (double) sSceneHeight / sHeight : sViewport.height;
        const double slope = fmax(fabs(x) * 2 / vw, fabs(y) * 2 / vh);
        offset = 2.0f * fmin(slope, 0.05);
    }
    offset += (sHomogeneousDepth ? 4.0f : 2.0f) / 8388608.0f;
    a[2] -= offset * a[3];
    b[2] -= offset * b[3];
    c[2] -= offset * c[3];
}

static void gfx_bgfx_draw_triangles(float buf_vbo[], size_t buf_vbo_len, size_t buf_vbo_num_tris) {
    const struct CCFeatures *cc = &sProgram->cc;
    uint32_t count = 3 * buf_vbo_num_tris;

    const size_t num_floats = buf_vbo_num_tris > 0 ? buf_vbo_len / count : 0;
    struct Texture *own = &sTextures[cc->used_textures[0] ? sSelected[0] : 0];
    const bool in_world = sInScene && gSceneEffects.valid;

    if (count == 0 || !prepare_view()) {
        return;
    }
    if (own->railing && in_world && draw_railings(buf_vbo, num_floats, buf_vbo_num_tris)) {
        return;
    }
    if (own->tree_shadow && in_world && gSceneEffects.num_trees > 0) {
        buf_vbo_num_tris = without_tree_shadows(buf_vbo, num_floats, buf_vbo_num_tris);
        buf_vbo_len = 3 * buf_vbo_num_tris * num_floats;
        count = 3 * buf_vbo_num_tris;
        if (count == 0) {
            return;
        }
    }
    const enum ObjectKind object = object_kind();
    // What is sent with the vertices of the player and of treasures isn't what the others expect
    const bool special = sObjects.part != BODY_PART_NONE && gSceneEffects.valid;
    const bool water = own->water != 0 && configWater && in_world && !special;
    if (water) {
        sScene.water = own->water;
        copy_behind_water();
        prepare_view();
    }

    const struct HdMaterial *material = water || special ? NULL : current_material(buf_vbo);
    const bool with_surface = material != NULL || water;
    // How many are drawn as they are. All of them have a shadow.
    const uint32_t flat = material != NULL ? 3 * draw_bars(buf_vbo, num_floats, buf_vbo_num_tris, material) : count;
    const size_t stride = with_surface ? sizeof(struct MaterialVertex) : object != OBJECT_PLAIN ? sizeof(struct ObjectVertex) : sizeof(struct Vertex);
    bgfx_transient_vertex_buffer_t buffer;
    bgfx_alloc_transient_vertex_buffer(&buffer, count, with_surface ? &sMaterialLayout : object != OBJECT_PLAIN ? &sObjectLayout : &sLayout);
    const float *in = buf_vbo;
    for (uint32_t i = 0; i < count; i++) {
        struct Vertex *out = (struct Vertex *) (buffer.data + i * stride);
        memset(out, 0, stride);
        in = read_vertex(in, out);
        if (with_surface) {
            struct MaterialVertex *m = (struct MaterialVertex *) out;
            memcpy(m->surface, in, sizeof(m->surface));
            memcpy(m->smooth, in + 3, 3 * sizeof(float));
            m->lit = in[3] * in[3] + in[4] * in[4] + in[5] * in[5] > 2.0f ? 1.0f : 0.0f;
            memcpy(m->of_triangle, in + 6, sizeof(m->of_triangle));
            memcpy(m->edges, in + 27, sizeof(m->edges));
            memcpy(m->seams, in + 31, sizeof(m->seams));
            m->unused[0] = in[35];
            if (sDecal && i % 3 == 2) {
                lift_triangle((float *) (buffer.data + (i - 2) * stride), (float *) (buffer.data + (i - 1) * stride), out->position);
            }
        }
        if (object != OBJECT_PLAIN) {
            struct ObjectVertex *o = (struct ObjectVertex *) out;
            memcpy(o->surface, in, 6 * sizeof(float));
            memcpy(o->own, in + 15, sizeof(o->own)); // In place of the first neighbor
        }
        in += SURFACE_FLOATS;
    }
    if ((size_t) (in - buf_vbo) != buf_vbo_len) {
        abort(); // The layout isn't that of gfx_pc.c
    }

    if (flat == 0) {
        keep_for_shadow(&buffer, count, own);
        if (!water && !sDecal && !special && (!sUseAlpha || cc->opt_alpha)) {
            keep_for_sun_shadow(&buffer, count, own);
        }
        return;
    }
    set_textures();
    if (object != OBJECT_PLAIN) {
        set_object(object);
    }
    if (material != NULL) {
        set_material(material);
    }
    if (water) {
        float average[4]; // The last one: the smallest version of the image has it, if there is more than one
        const bool replaced = own->image != NULL && hd_image_ready(own->image) && own->image->mips > 1;
        memcpy(average, own->average, sizeof(own->average));
        average[3] = replaced ? own->image->mips : 0.0f;
        set_water(average);
    }

    uint64_t state = WRITE_COLOR | BGFX_STATE_MSAA;
    if (sDepthTest) { // Without the test OpenGL doesn't write the depth either
        state |= BGFX_STATE_DEPTH_TEST_LEQUAL | (sDepthMask ? BGFX_STATE_WRITE_Z : 0);
    }
    // In the scene the alpha is kept for its end: 1 for what is solid, 0 for casters, which have no shadow of their own on them,
    // and for water how much of the ground is seen
    const bool caster = sScene.caster != 0 && in_world;
    const uint64_t source = sUseAlpha && !water ? BGFX_STATE_BLEND_SRC_ALPHA : BGFX_STATE_BLEND_ONE;
    const uint64_t rest = sUseAlpha && !water ? BGFX_STATE_BLEND_INV_SRC_ALPHA : BGFX_STATE_BLEND_ZERO;
    if (caster) {
        state |= BGFX_STATE_BLEND_FUNC_SEPARATE(source, rest, BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_ZERO);
    } else if (sUseAlpha && !water) {
        state |= BGFX_STATE_BLEND_FUNC_SEPARATE(source, rest, BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);
    }
    bgfx_set_state(state, 0);
    bgfx_set_scissor(sDrawScissor[0], sDrawScissor[1], sDrawScissor[2], sDrawScissor[3]);
    bgfx_set_transient_vertex_buffer(0, &buffer, 0, flat);
    bgfx_submit(sView, object != OBJECT_PLAIN ? sObjects.program : water ? sScene.water_program : material != NULL ? sMaterialProgram : sDecal ? sDecalProgram : sGameProgram, 0, BGFX_DISCARD_ALL);

    keep_for_shadow(&buffer, count, own);
    if (!water && !sDecal && !special && (!sUseAlpha || cc->opt_alpha)) {
        keep_for_sun_shadow(&buffer, count, own);
    }
    if (configGrass != 0 && in_world && sDepthTest && own->lawn != 0) {
        if (own->lawn <= 3) {
            const int detail = own->lawn == 1 ? (gSceneEffects.chosen_pools ? 1 : 2) : 0;
            draw_grass(buf_vbo, num_floats, buf_vbo_num_tris, false, 0);
            if (own->lawn == 2 || detail > 0) {
                draw_grass(buf_vbo, num_floats, buf_vbo_num_tris, true, detail);
            }
            if (detail > 0) {
                // Sculpted 3D visible above-grass rock/pebble clusters across the whole level
                draw_grass(buf_vbo, num_floats, buf_vbo_num_tris, true, detail + 20);
            }
        } else if (own->lawn == 4 || own->lawn == 6) {
            // Desert sand (lawn 4 -> 3) & Mountain ground (lawn 6 -> 5): sculpted 3D biome rocks
            // Snow surfaces (lawn 5) stay completely clean powdery snow (no rocks or ice spikes!)
            const int biome = own->lawn == 4 ? 3 : 5;
            draw_grass(buf_vbo, num_floats, buf_vbo_num_tris, true, biome + 20);
        }
    }
}

static void on_parallel_for(bgfx_callback_interface_t *self, uint32_t num, uint32_t grain, bgfx_job_fn_t fn, void *data) {
    (void) self, (void) grain;
    fn(0, num, data);
}

/* Frames */

static void gfx_bgfx_on_resize(void) {
}

static void gfx_bgfx_start_frame(void) {
    static int framesToRepeat;
    uint32_t width, height;

    gfx_sdl.get_dimensions(&width, &height);
    if ((width != sWidth || height != sHeight || sSmoothHud != wants_smooth_hud()) && width > 0 && height > 0) { // It has no size when minimized
        sSmoothHud = wants_smooth_hud();
        sWidth = width;
        sHeight = height;
        bgfx_swap_chain_t chain = swap_chain(NULL);
        bgfx_reset(reset_flags(), &chain);
        framesToRepeat = FRAMES_TO_SETTLE;
    } else if (framesToRepeat > 0 && --framesToRepeat == 0 && sRenderers[sCurrent].type == BGFX_RENDERER_TYPE_VULKAN) {
        // After leaving fullscreen the driver still says the old size for a moment, and the image would stay in a corner
        sResetToggle ^= BGFX_RESET_FLUSH_AFTER_RENDER;
        bgfx_swap_chain_t chain = swap_chain(NULL);
        bgfx_reset(reset_flags(), &chain);
    }
    hd_textures_poll();
    sFrame++;
    sTime = fmodf(sTime + 1.0f / (30 * gFramesPerUpdate), 3600.0f);
    sView = -1;
    sObjects.fading = false;
    begin_scene();
}

static void gfx_bgfx_end_frame(void) {
    gfx_bgfx_scene_end(); // Unless the game already did, before the HUD
}

static void gfx_bgfx_finish_render(void) {
}

void gfx_bgfx_present(void) {
    static int shown;
    char shot_path[128];

    if (photo_mode_take_screenshot(shot_path, sizeof(shot_path))) {
        bgfx_request_screen_shot(sWindow, shot_path);
    }
    bgfx_frame(BGFX_FRAME_NONE);
    if (shown < FRAMES_TO_TRUST && ++shown == FRAMES_TO_TRUST) {
        remove(STARTING_FILE);
    }
}

struct GfxRenderingAPI gfx_bgfx_api = {
    .z_is_from_0_to_1 = gfx_bgfx_z_is_from_0_to_1,
    .unload_shader = gfx_bgfx_unload_shader,
    .load_shader = gfx_bgfx_load_shader,
    .create_and_load_new_shader = gfx_bgfx_create_and_load_new_shader,
    .lookup_shader = gfx_bgfx_lookup_shader,
    .shader_get_info = gfx_bgfx_shader_get_info,
    .new_texture = gfx_bgfx_new_texture,
    .select_texture = gfx_bgfx_select_texture,
    .upload_texture = gfx_bgfx_upload_texture,
    .set_sampler_parameters = gfx_bgfx_set_sampler_parameters,
    .set_depth_test = gfx_bgfx_set_depth_test,
    .set_depth_mask = gfx_bgfx_set_depth_mask,
    .set_zmode_decal = gfx_bgfx_set_zmode_decal,
    .set_viewport = gfx_bgfx_set_viewport,
    .set_scissor = gfx_bgfx_set_scissor,
    .set_use_alpha = gfx_bgfx_set_use_alpha,
    .draw_triangles = gfx_bgfx_draw_triangles,
    .init = gfx_bgfx_init,
    .on_resize = gfx_bgfx_on_resize,
    .start_frame = gfx_bgfx_start_frame,
    .end_frame = gfx_bgfx_end_frame,
    .finish_render = gfx_bgfx_finish_render,
    .set_texture_source = gfx_bgfx_set_texture_source,
    .texture_reload_needed = gfx_bgfx_texture_reload_needed,
    .scene_end = gfx_bgfx_scene_end,
    .fade_begin = gfx_bgfx_fade_begin,
    .fade_end = gfx_bgfx_fade_end,
    .set_caster = gfx_bgfx_set_caster,
    .set_player = gfx_bgfx_set_player,
    .draw_tree = gfx_bgfx_draw_tree,
    .draw_sky = gfx_bgfx_draw_sky,
    .seam_color = gfx_bgfx_seam_color,
    .add_world_shadow = gfx_bgfx_add_world_shadow,
    .wants_surface = true,
};

#endif
