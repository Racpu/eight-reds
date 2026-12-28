// Draws with DirectX 11, DirectX 12, OpenGL 4.3 or Vulkan, through bgfx (https://github.com/bkaradzic/bgfx)
#ifdef ENABLE_BGFX

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _LANGUAGE_C
#define _LANGUAGE_C
#endif
#include <PR/gbi.h>

#include "SDL.h"
#include "SDL_syswm.h" // With windows.h
#undef near
#undef far

#include <bgfx/c99/bgfx.h>

#include "../configfile.h"
#include "../graphics_options.h"
#include "gfx_bgfx.h"
#include "gfx_bgfx_shaders.h"
#include "gfx_cc.h"
#include "gfx_pc.h"
#include "gfx_sdl.h"

#define MAX_TEXTURES 4096
#define MAX_PROGRAMS 128
#define STARTING_FILE "motor_a_abrir.txt" // There while a renderer starts. If it stays, that one closed the game.
#define FRAMES_TO_SETTLE 15 // After the window changed its size
#define FRAMES_TO_TRUST 30

// The same for all. What a shader of the game doesn't use is left at zero.
struct Vertex {
    float position[4];
    float tex[2];
    float fog[4];
    float inputs[4][4];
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
};

static const struct {
    bgfx_renderer_type_t type;
    const char *name;
} sRenderers[NUM_RENDERERS] = {
    [RENDERER_DX11] = { BGFX_RENDERER_TYPE_DIRECT3D11, "DirectX 11" },
    [RENDERER_DX12] = { BGFX_RENDERER_TYPE_DIRECT3D12, "DirectX 12" },
    [RENDERER_OPENGL] = { BGFX_RENDERER_TYPE_OPENGL, "OpenGL" },
    [RENDERER_VULKAN] = { BGFX_RENDERER_TYPE_VULKAN, "Vulkan" },
    [RENDERER_CLASSIC] = { BGFX_RENDERER_TYPE_COUNT, "OpenGL classico" },
};

static enum Renderer sCurrent;
static bool sHomogeneousDepth;
static uint32_t sWidth, sHeight;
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
static int sView;           // Each change of the viewport needs another one. 0 only clears the window.
static bool sViewportChanged;

static bgfx_vertex_layout_t sLayout;
static bgfx_program_handle_t sGameProgram, sDecalProgram;
static bgfx_uniform_handle_t sTexUniforms[2], sColorUniform, sAlphaUniform, sOptionsUniform, sFrameUniform;

/* What bgfx asks of us */

static void on_fatal(bgfx_callback_interface_t *self, const char *file, uint16_t line, bgfx_fatal_t code, const char *text) {
    (void) self;
    fprintf(stderr, "bgfx: %s (%d, %s:%u)\n", text, code, file, line);
    if (code == BGFX_FATAL_DEBUG_CHECK || code == BGFX_FATAL_UNABLE_TO_INITIALIZE) {
        return; // bgfx_init says that it failed
    }
    char message[512];
    snprintf(message, sizeof(message), "O motor %s parou: %s\nAbre o jogo outra vez, ou escolhe outro motor nos Graficos.", sRenderers[sCurrent].name, text);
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
static void on_screen_shot(bgfx_callback_interface_t *self, const char *path, uint32_t width, uint32_t height, uint32_t pitch,
                           bgfx_texture_format_t format, const void *data, uint32_t size, bool yflip) {
    (void) self, (void) path, (void) width, (void) height, (void) pitch, (void) format, (void) data, (void) size, (void) yflip;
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

static uint32_t reset_flags(void) {
    return BGFX_RESET_VSYNC | sResetToggle;
}

static bgfx_swap_chain_t swap_chain(const bgfx_swap_chain_t *defaults) {
    static bgfx_swap_chain_t chain;
    if (defaults != NULL) {
        SDL_SysWMinfo info;
        SDL_VERSION(&info.version);
        chain = *defaults;
        if (SDL_GetWindowWMInfo(gfx_sdl_get_window(), &info)) {
            chain.nwh = info.info.win.window;
        }
    }
    chain.width = sWidth;
    chain.height = sHeight;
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
    init.reset = reset_flags();
    init.swapChain = swap_chain(&init.swapChain);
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

#define SHADER(name) (renderer == RENDERER_VULKAN ? bgfx_copy(name##_spv, sizeof(name##_spv)) \
                      : renderer == RENDERER_OPENGL ? bgfx_copy(name##_glsl, sizeof(name##_glsl)) \
                      : bgfx_copy(name##_dxbc, sizeof(name##_dxbc)))

static void create_resources(enum Renderer renderer) {
    static const uint8_t white[4] = { 255, 255, 255, 255 };

    bgfx_vertex_layout_begin(&sLayout, bgfx_get_renderer_type());
    bgfx_vertex_layout_add(&sLayout, BGFX_ATTRIB_POSITION, 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
    bgfx_vertex_layout_add(&sLayout, BGFX_ATTRIB_TEXCOORD0, 2, BGFX_ATTRIB_TYPE_FLOAT, false, false);
    for (int i = 0; i < 5; i++) {
        bgfx_vertex_layout_add(&sLayout, BGFX_ATTRIB_TEXCOORD1 + i, 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
    }
    bgfx_vertex_layout_end(&sLayout);

    sGameProgram = bgfx_create_program(bgfx_create_shader(SHADER(vs_game)), bgfx_create_shader(SHADER(fs_game)), true);
    sDecalProgram = bgfx_create_program(bgfx_create_shader(SHADER(vs_game)), bgfx_create_shader(SHADER(fs_game_decal)), true);
    sTexUniforms[0] = bgfx_create_uniform("s_tex0", BGFX_UNIFORM_TYPE_SAMPLER, 1);
    sTexUniforms[1] = bgfx_create_uniform("s_tex1", BGFX_UNIFORM_TYPE_SAMPLER, 1);
    sColorUniform = bgfx_create_uniform("u_color", BGFX_UNIFORM_TYPE_VEC4, 1);
    sAlphaUniform = bgfx_create_uniform("u_alpha", BGFX_UNIFORM_TYPE_VEC4, 1);
    sOptionsUniform = bgfx_create_uniform("u_options", BGFX_UNIFORM_TYPE_VEC4, 1);
    sFrameUniform = bgfx_create_uniform("u_frame", BGFX_UNIFORM_TYPE_VEC4, 1);

    sTextures[0].handle = bgfx_create_texture_2d(1, 1, false, 1, BGFX_TEXTURE_FORMAT_RGBA8, 0, bgfx_copy(white, sizeof(white)), 0);
    sTextures[0].valid = true;
}

static void gfx_bgfx_init(void) {
    const int failed = failed_before();
    const enum Renderer wanted = configRenderer < RENDERER_CLASSIC ? configRenderer : RENDERER_DX11;

    gfx_sdl.get_dimensions(&sWidth, &sHeight);

    // The chosen one, and then the others
    bool started = (int) wanted != failed && start_renderer(wanted);
    for (int i = 0; i < RENDERER_CLASSIC && !started; i++) {
        started = i != (int) wanted && i != failed && start_renderer(i);
    }
    if (!started) {
        remove(STARTING_FILE);
        configRenderer = RENDERER_CLASSIC;
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Eight Reds", "Nenhum dos motores graficos arrancou.\nAbre o jogo outra vez: vai usar o OpenGL classico.", NULL);
        exit(1); // This saves the settings
    }
    if (sCurrent != configRenderer) {
        fprintf(stderr, "%s failed. Using %s\n", sRenderers[wanted].name, sRenderers[sCurrent].name);
        configRenderer = sCurrent;
    }
    sHomogeneousDepth = bgfx_get_caps()->homogeneousDepth;
    create_resources(sCurrent);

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
}

static uint32_t wrap_mode(uint32_t val, uint32_t clamp, uint32_t mirror) {
    return val & G_TX_CLAMP ? clamp : val & G_TX_MIRROR ? mirror : 0;
}

static void gfx_bgfx_set_sampler_parameters(int tile, bool linear_filter, uint32_t cms, uint32_t cmt) {
    sTextures[sSelected[tile]].sampler = wrap_mode(cms, BGFX_SAMPLER_U_CLAMP, BGFX_SAMPLER_U_MIRROR) | wrap_mode(cmt, BGFX_SAMPLER_V_CLAMP, BGFX_SAMPLER_V_MIRROR)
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

static int clamp(int value, int low, int high) {
    return value < low ? low : value > high ? high : value;
}

static void gfx_bgfx_draw_triangles(float buf_vbo[], size_t buf_vbo_len, size_t buf_vbo_num_tris) {
    const struct CCFeatures *cc = &sProgram->cc;
    const bool has_tex = cc->used_textures[0] || cc->used_textures[1];
    const int input_size = cc->opt_alpha ? 4 : 3;
    const uint32_t count = 3 * buf_vbo_num_tris;
    const float frame[4] = { sFrame, sViewport.height, 0, 0 };

    // From the lower left corner to the upper left one
    const int left = clamp(sScissor.x, 0, sWidth), right = clamp(sScissor.x + sScissor.width, 0, sWidth);
    const int top = clamp((int) sHeight - sScissor.y - sScissor.height, 0, sHeight), bottom = clamp((int) sHeight - sScissor.y, 0, sHeight);
    if (count == 0 || left >= right || top >= bottom || sViewport.width <= 0 || sViewport.height <= 0) {
        return;
    }

    if (sViewportChanged) {
        if (sView + 1 < (int) bgfx_get_caps()->limits.maxViews) {
            sView++;
        }
        bgfx_set_view_mode(sView, BGFX_VIEW_MODE_SEQUENTIAL);
        bgfx_set_view_clear(sView, BGFX_CLEAR_NONE, 0, 1.0f, 0);
        bgfx_set_view_rect(sView, sViewport.x, (int) sHeight - sViewport.y - sViewport.height, sViewport.width, sViewport.height, 0.0f, 1.0f);
        sViewportChanged = false;
    }

    bgfx_transient_vertex_buffer_t buffer;
    bgfx_alloc_transient_vertex_buffer(&buffer, count, &sLayout);
    struct Vertex *out = (struct Vertex *) buffer.data;
    const float *in = buf_vbo;
    for (uint32_t i = 0; i < count; i++, out++) {
        memset(out, 0, sizeof(*out));
        memcpy(out->position, in, sizeof(out->position));
        in += 4;
        if (has_tex) {
            memcpy(out->tex, in, sizeof(out->tex));
            in += 2;
        }
        if (cc->opt_fog) {
            memcpy(out->fog, in, sizeof(out->fog));
            in += 4;
        }
        for (int j = 0; j < cc->num_inputs; j++) {
            out->inputs[j][3] = 1.0f;
            memcpy(out->inputs[j], in, input_size * sizeof(float));
            in += input_size;
        }
    }
    if ((size_t) (in - buf_vbo) != buf_vbo_len) {
        abort(); // The layout isn't that of gfx_pc.c
    }

    for (int i = 0; i < 2; i++) {
        const struct Texture *texture = &sTextures[cc->used_textures[i] ? sSelected[i] : 0];
        if (!texture->valid) {
            texture = &sTextures[0];
        }
        bgfx_set_texture(i, sTexUniforms[i], texture->handle, texture->sampler);
    }
    bgfx_set_uniform(sColorUniform, sProgram->color, 1);
    bgfx_set_uniform(sAlphaUniform, sProgram->alpha, 1);
    bgfx_set_uniform(sOptionsUniform, sProgram->options, 1);
    bgfx_set_uniform(sFrameUniform, frame, 1);

    uint64_t state = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A;
    if (sDepthTest) { // Without the test OpenGL doesn't write the depth either
        state |= BGFX_STATE_DEPTH_TEST_LEQUAL | (sDepthMask ? BGFX_STATE_WRITE_Z : 0);
    }
    if (sUseAlpha) {
        state |= BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA);
    }
    bgfx_set_state(state, 0);
    bgfx_set_scissor(left, top, right - left, bottom - top);
    bgfx_set_transient_vertex_buffer(0, &buffer, 0, count);
    bgfx_submit(sView, sDecal ? sDecalProgram : sGameProgram, 0, BGFX_DISCARD_ALL);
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
    if ((width != sWidth || height != sHeight) && width > 0 && height > 0) { // It has no size when minimized
        sWidth = width;
        sHeight = height;
        bgfx_swap_chain_t chain = swap_chain(NULL);
        bgfx_reset(reset_flags(), &chain);
        framesToRepeat = FRAMES_TO_SETTLE;
    } else if (framesToRepeat > 0 && --framesToRepeat == 0 && gfx_bgfx_current() == RENDERER_VULKAN) {
        // After leaving fullscreen the driver still says the old size for a moment, and the image would stay in a corner
        sResetToggle ^= BGFX_RESET_FLUSH_AFTER_RENDER;
        bgfx_swap_chain_t chain = swap_chain(NULL);
        bgfx_reset(reset_flags(), &chain);
    }
    sFrame++;
    sView = 0;
    sViewportChanged = true;
    bgfx_set_view_mode(0, BGFX_VIEW_MODE_SEQUENTIAL);
    bgfx_set_view_clear(0, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x000000FF, 1.0f, 0);
    bgfx_set_view_rect(0, 0, 0, sWidth, sHeight, 0.0f, 1.0f);
    bgfx_touch(0);
}

static void gfx_bgfx_end_frame(void) {
}

static void gfx_bgfx_finish_render(void) {
}

void gfx_bgfx_present(void) {
    static int shown;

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
};

#endif
