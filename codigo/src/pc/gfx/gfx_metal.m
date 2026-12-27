// Native Metal renderer for macOS on Apple silicon

#if defined(__APPLE__) && defined(ENABLE_METAL)

#import <Metal/Metal.h>
#import <MetalFX/MetalFX.h>
#import <MetalPerformanceShaders/MetalPerformanceShaders.h>
#import <QuartzCore/CAMetalLayer.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "gfx_cc.h"
#include "gfx_metal.h"
#include "gfx_sdl.h"
#include "grass.h"
#include "hd_textures.h"
#include "trees.h"
#include "../graphics_options.h"
#include "../ground.h"

#define FRAMES_IN_FLIGHT 3
#define VERTEX_CHUNK_SIZE (2 * 1024 * 1024)
#define MAX_SHADERS 256
#define COLOR_FORMAT MTLPixelFormatBGRA8Unorm
#define DEPTH_FORMAT MTLPixelFormatDepth32Float

// Same values as G_TX_MIRROR and G_TX_CLAMP. PR/gbi.h can't be included together with Apple's headers.
#define TX_MIRROR 1
#define TX_CLAMP 2

enum SurfaceKind { KIND_PLAIN, KIND_MATERIAL, KIND_WATER, KIND_PLAYER, KIND_TREASURE, KIND_PAINTED, KIND_BARS, NUM_KINDS };

struct ShaderProgram {
    uint32_t shader_id;
    uint8_t num_inputs;
    bool used_textures[2], has_alpha;
    bool used_noise;
    __strong MTLRenderPipelineDescriptor *descs[NUM_KINDS];
    __strong id<MTLRenderPipelineState> pipelines[2][NUM_KINDS][3]; // [caster], and for 1, 2 and 4 samples per pixel. Made when needed.
};

@interface GfxMetalTexture : NSObject {
@public
    float average[3]; // Color
    float bars_thickest; // Like in BarsUniforms
    int bars_wrap[2]; // That the map was made for
}
@property(nonatomic) BOOL bars; // Metal bars with nothing in between
@property(nonatomic, strong) id<MTLTexture> bars_map;
@property(nonatomic, strong) id<MTLTexture> texture;
@property (nonatomic) int linear;
@property(nonatomic) int wrapS, wrapT; // Like in the uniforms of the materials
@property(nonatomic) BOOL hd; // Replaced by one from a texture pack
@property(nonatomic) int water; // Like in hd_textures_water
@property(nonatomic) int lawn; // Like in hd_textures_lawn
@property(nonatomic) enum GroundKind ground;
@property(nonatomic) BOOL tree_shadow; // Painted on the ground
@property(nonatomic) BOOL railing;
@property(nonatomic, strong) HdMaterial *overgrown; // Used instead of the material where grass grows, or nil
@property(nonatomic, strong) HdMaterial *material; // Used instead, or nil
@property(nonatomic) NSUInteger generation; // Changes with each upload
@end
@implementation GfxMetalTexture
@end

// Must match struct FrameUniforms in the generated shaders
struct FrameUniforms {
    int32_t frame_count;
    int32_t window_height;
};

// Must match struct Effects in effects_source
struct EffectUniforms {
    float near, far, tan_half_fov, aspect;
    float haze[4]; // Color, density
    float wetness;
    int32_t occlusion, bloom, color;
    float axes[3][4], camera[4]; // Time in the last one
    float water[4]; // Color, and 1 when the camera is in it
    float shadow[4]; // Center of the shadow map and half of its size, or 0 without one
    float air[4]; // Height of the water, and whether there is open sky above it
    float light[4], sun[4], lean[4]; // Strength of the shadows, night
    float player[4];
};

// Triangles that are drawn again for the shadows
struct CasterDraw {
    __unsafe_unretained id<MTLBuffer> buffer;
    __unsafe_unretained id<MTLTexture> texture; // Only when it has holes
    __unsafe_unretained id<MTLSamplerState> sampler;
    size_t offset, num_vertices;
    uint32_t stride;
    int caster;
};
#define MAX_CASTER_DRAWS 4096
#define SHADOW_MAP_SIZE 2048

static struct {
    CAMetalLayer *layer;
    id<MTLDevice> device;
    id<MTLCommandQueue> queue;
    // Those of the HUD and the menus, and of the scene with the filter that was chosen
    id<MTLSamplerState> samplers[2][2][3][3]; // [scene][linear][cms][cmt]
    id<MTLSamplerState> hd_samplers[2][3][3];
    id<MTLSamplerState> surface_sampler;
    id<MTLDepthStencilState> depth_states[2][2]; // [test][write]
    id<MTLTexture> depth_texture; // For the HUD
    id<MTLTexture> hud_color; // With several samples, if its models have smooth edges. Only exists on the tiles of the GPU, like the depth.

    // The 3D scene is drawn here, then copied with effects to the drawable, where the HUD is drawn
    int sample_shift; // 0, 1 or 2 for 1, 2 or 4 samples
    int pass_sample_shift; // Of the current encoder
    bool in_scene;
    id<MTLTexture> scene_color, scene_depth;
    // When the scene has less pixels than the window
    id<MTLTexture> composed, enlarged;
    id<MTLFXSpatialScaler> scaler API_AVAILABLE(macos(13.0));
    id<MTLRenderPipelineState> compose_pipeline, copy_pipelines[2]; // [with several samples]
    id<MTLTexture> multisample_color, multisample_depth;
    id<MTLTexture> occlusion, bloom_source, bloom;
    id<MTLTexture> behind_color, behind_depth, behind_coarse; // The scene without the water
    bool behind_copied; // In this frame
    id<MTLTexture> before_color, before_depth, fading_depth; // The scene without the object that fades, and the depth with it
    bool fading;
    id<MTLRenderPipelineState> fade_pipelines[2][3]; // [depth][sample shift]
    MTLRenderPipelineDescriptor *fade_descs[2];
    id<MTLDepthStencilState> depth_always;
    id<MTLTexture> shadow_map, shadow_depth;
    id<MTLTexture> white;
    id<MTLTexture> leaves; // One image for each kind
    MTLRenderPipelineDescriptor *tree_desc;
    id<MTLRenderPipelineState> tree_pipelines[3], tree_shadow_pipeline;
    id<MTLRenderPipelineState> shadow_pipelines[2], print_pipeline; // [with holes]
    id<MTLDepthStencilState> shadow_depth_state;
    struct CasterDraw caster_draws[MAX_CASTER_DRAWS];
    int num_caster_draws;
    bool water_wanted; // There was water in the frame before
    bool can_continue; // The samples are kept in memory, so that the scene can go on in another pass
    int water; // The kind that was drawn last
    id<MTLRenderPipelineState> grass_pipelines[2][3]; // [flowers][sample shift]
    MTLRenderPipelineDescriptor *grass_descs[2];
    id<MTLBuffer> grass_indices, flower_indices;
    id<MTLRenderPipelineState> railing_pipelines[3]; // [sample shift]
    MTLRenderPipelineDescriptor *railing_desc;
    id<MTLBuffer> railing_indices;
    id<MTLRenderPipelineState> distances_pipeline, occlusion_blur_pipeline;
    id<MTLTexture> distances, rough_occlusion;
    id<MTLRenderPipelineState> coarse_pipeline, occlusion_pipeline, bloom_pipeline, final_pipelines[2];
    MPSImageGaussianBlur *blur;

    // Vertex data is written straight to shared memory. Each frame in flight has its own chunks.
    dispatch_semaphore_t frame_semaphore;
    NSMutableArray<id<MTLBuffer>> *vertex_chunks[FRAMES_IN_FLIGHT];
    size_t frame_index;
    size_t chunk_index;
    size_t chunk_pos;

    // Only valid between start_frame and finish_render
    id<CAMetalDrawable> drawable;
    id<MTLCommandBuffer> command_buffer;
    id<MTLRenderCommandEncoder> encoder;
} mtl;

static struct ShaderProgram shader_program_pool[MAX_SHADERS];
static size_t shader_program_pool_size;
static NSMutableArray<GfxMetalTexture *> *textures;

// State requested by gfx_pc
static struct {
    struct ShaderProgram *shader;
    int active_tile;
    uint32_t texture_ids[2];
    bool depth_test;
    bool depth_mask;
    bool zmode_decal;
    int viewport[4]; // x, y (from the bottom), width, height
    int scissor[4];
    uint32_t frame_count;
    int caster; // Index in gSceneEffects.casters
    int player; // The enum BodyPart that is drawn
    double time; // Seconds, starting again after an hour
    double blown; // The sum of the wind over that time. Multiplying them would make everything jump when the wind changes.
} state;

// State already set on the current encoder
static struct {
    __unsafe_unretained id pipeline;
    __unsafe_unretained id depth_state;
    __unsafe_unretained id textures[2];
    __unsafe_unretained id samplers[2];
    __unsafe_unretained id vertex_buffer;
    __unsafe_unretained id material;
    int wrap[2], ground; // That the material was set with
    int decal;
    bool viewport_valid;
    bool scissor_valid;
    bool scissor_empty;
    bool uniforms_valid;
    bool water_valid, player_valid;
} applied;

static void fatal(const char *what, NSError *error) {
    fprintf(stderr, "Metal: %s: %s\n", what, error != nil ? error.localizedDescription.UTF8String : "unknown error");
    exit(1);
}

static bool gfx_metal_z_is_from_0_to_1(void) {
    return true;
}

static void gfx_metal_unload_shader(struct ShaderProgram *old_prg) {
    (void) old_prg;
}

static void gfx_metal_load_shader(struct ShaderProgram *new_prg) {
    state.shader = new_prg;
}

/* Surfaces with relief */

// Must match struct Material in surface_source
struct MaterialPart {
    float tint[3];
    float size;
    float depth;
    int32_t mapping;
    float round, gloss;
};
struct MaterialUniforms {
    struct MaterialPart parts[2];
    float repeat[2];
    int32_t mode;
    float relief;  // 1 is the real one
    float wetness;
    int32_t wrap[2]; // 0 = repeat, 1 = mirror, 2 = clamp. Only for modes 3 and 4.
    float time;
    float puddles, mud, soil; // Soil: 1 if it can turn to mud
    float sky[3];
    float eye[3], light_from[3]; // The camera and the direction to the sun, in the world
    int32_t chosen; // The pools are those of the castle
    float metal, rust;
    int32_t cool; // Like in HdMaterial. The size is a multiple of 8.
};

/* The player in the rain, in the snow and after a swim */

// Must match struct Body in player_source
struct BodyUniforms {
    float camera[4], light_from[4]; // Time in the first one
    float wet[2], snow, feet, water;
    float mud;
    float unused[2];
};

static NSString *const player_source = @R"MSL(
struct Body {
    float4 camera, light_from;
    float2 wet;
    float snow, feet, water, mud;
};
static float body_hash(float3 p) {
    p = fract(p * float3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.x + p.y) * p.z);
}
static float body_noise(float3 p) {
    float3 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float4 a = float4(body_hash(i), body_hash(i + float3(1, 0, 0)), body_hash(i + float3(0, 1, 0)), body_hash(i + float3(1, 1, 0)));
    float4 b = float4(body_hash(i + float3(0, 0, 1)), body_hash(i + float3(1, 0, 1)), body_hash(i + float3(0, 1, 1)), body_hash(i + float3(1, 1, 1)));
    float4 c = mix(a, b, f.z);
    float2 d = mix(c.xz, c.yw, f.x);
    return mix(d.x, d.y, f.y);
}

// p and n are in the world, own is the place on this part of the body
static float3 weathered(float3 c, float3 p, float3 n, float3 own, constant Body &b) {
    if (dot(n, n) < 0.01) {
        return c;
    }
    n = normalize(n);
    float3 view = normalize(b.camera.xyz - p), light = b.light_from.xyz;
    float wet = mix(b.wet.x, b.wet.y, smoothstep(45.0, 75.0, p.y - b.feet)) * smoothstep(-4.0, 4.0, p.y - b.water);
    if (wet > 0.0) {
        // Single drops first, then all of it
        float spots = 0.65 * body_noise(own * 0.42) + 0.35 * body_noise(own * 0.95 + 9.0);
        float k = smoothstep(spots - 0.12, spots + 0.12, wet * 1.35 - 0.12);
        float grey = dot(c, float3(0.3, 0.59, 0.11));
        // Not as dark on white and while there are only drops, which would look like dirt
        c = mix(c, max(mix(float3(grey), c, 1.14), 0.0) * mix(0.72, 0.84, smoothstep(0.35, 0.8, grey)), k * smoothstep(0.0, 0.75, wet));
        // Water runs down along him
        float3 q = float3(own.y * 0.34 + own.x * 0.05, p.y * 0.085 + b.camera.w * 0.75, own.z * 0.34);
        float runs = smoothstep(0.66, 0.80, body_noise(q)) * (1.0 - smoothstep(0.75, 0.98, abs(n.y)));
        float3 rough = float3(body_noise(own * 0.6), body_noise(own * 0.6 + 17.0), body_noise(own * 0.6 + 31.0)) - 0.5;
        float3 m = normalize(n + rough * 0.26);
        float gleam = pow(saturate(dot(m, normalize(light + view))), 40.0) * 0.46 + pow(1.0 - saturate(dot(n, view)), 3.5) * 0.22 + runs * 0.13;
        c += float3(0.92, 0.97, 1.0) * gleam * k * (1.0 - 0.6 * saturate(c));
    }
    if (b.mud > 0.0) {
        // Splashes first, then all of it
        float fine = body_noise(own * 0.55 + 5.0), s = 0.50 * body_noise(own * 0.085 + 2.0) + 0.32 * body_noise(own * 0.21 + 7.0) + 0.18 * fine;
        float k = smoothstep(s - 0.035, s + 0.035, b.mud * 1.02 - 0.06);
        float3 earth = mix(float3(0.24, 0.15, 0.075), float3(0.37, 0.25, 0.145), fine);
        earth *= 0.62 + 0.55 * saturate(dot(normalize(n + (fine - 0.5) * 0.5), light));
        earth += float3(0.9, 0.95, 1.0) * (0.05 + 0.20 * b.wet.x) * pow(saturate(dot(n, normalize(light + view))), 22.0);
        c = mix(c, earth, 0.94 * k);
    }
    if (b.snow > 0.0) {
        float grains = body_noise(own * 0.30 + 3.0) - 0.5, fine = body_noise(own * 1.3) - 0.5;
        float k = smoothstep(-0.05, 0.09, n.y - mix(1.12, 0.42, b.snow) + grains * 0.62 + fine * 0.22);
        float3 white = float3(0.92, 0.95, 1.0) * (0.78 + 0.26 * saturate(dot(normalize(n + fine * 0.5), light))) * (1.0 + 0.10 * fine);
        c = mix(c, white, k * 0.96);
    }
    return c;
}
)MSL";

/* Stars and coins */

// Must match struct Treasure in treasure_source
struct TreasureUniforms {
    float camera[4], light_from[4]; // Time in the first one
    float deep[4], bright[4];       // Colors, then how much of the original shading is kept, and how dark the night is
};

static NSString *const treasure_source = @R"MSL(
struct Treasure {
    float4 camera, light_from, deep, bright;
};
// p and n are in the world
static float3 polished(float3 c, float3 p, float3 n, constant Treasure &t) {
    float v = max3(c.r, c.g, c.b), saturation = (v - min3(c.r, c.g, c.b)) / max(v, 0.001);
    // The eyes of stars stay as they are
    float k = smoothstep(0.12, 0.35, saturation) * smoothstep(0.05, 0.18, v), tone = pow(v, t.deep.w);
    if (t.deep.w < 0.5) {
        // The grooves of coins are dark gold, not black
        k = 1.0, tone = max(tone, 0.25);
    }

    float3 made = mix(t.deep.rgb, t.bright.rgb, smoothstep(0.35, 1.0, tone)) * (0.60 + 0.48 * tone);
    c = mix(c, made, 0.92 * k);
    if (dot(n, n) > 0.01) {
        n = normalize(n);
        c *= mix(1.0, 0.74 + 0.42 * saturate(0.35 + 0.65 * dot(n, t.light_from.xyz)), k);
        float3 view = normalize(t.camera.xyz - p), mirrored = reflect(-view, n);
        float shine = 0.75 * pow(saturate(dot(n, normalize(t.light_from.xyz + view))), 34.0) + 0.16 * smoothstep(0.0, 0.35, mirrored.y)
                      + 0.26 * pow(1.0 - saturate(dot(n, view)), 3.0);
        // Light that runs over it now and then
        shine += 0.45 * smoothstep(0.88, 1.0, sin(dot(p, float3(0.021, 0.030, 0.017)) - t.camera.w * 2.1));
        c += mix(t.bright.rgb, float3(1.0), 0.55) * shine * k * (1.0 - 0.45 * saturate(c));
    }
    // They stay bright at night, and the blue light doesn't turn yellow into green
    return c * mix(float3(1.0), float3(2.2, 1.12, 1.4), t.bright.w * k);
}
)MSL";

/* Cannons */

// Must match struct Paint in paint_source
struct PaintUniforms {
    float camera[4], light_from[4];
};

static NSString *const paint_source = @R"MSL(
struct Paint {
    float4 camera, light_from;
};
constexpr sampler wear_sampler(filter::linear, mip_filter::linear, address::repeat, max_anisotropy(8));

// Glossy paint on metal, with scratches. p and n are in the world, own is the place on the object, so that scratches turn with it.
static float3 painted(float3 c, float3 p, float3 n, float3 own, constant Paint &g, texture2d<float> wear) {
    if (dot(n, n) < 0.01) {
        return c;
    }
    float3 dx = dfdx(own), dy = dfdy(own), a = abs(normalize(cross(dx, dy) + float3(0.0, 0.0, 1e-9)));
    a = pow(a, 4.0);
    a /= a.x + a.y + a.z;
    const float s = 1.0 / 210.0;
    float3 w = wear.sample(wear_sampler, own.zy * s, gradient2d(dx.zy * s, dy.zy * s)).rgb * a.x
               + wear.sample(wear_sampler, own.xz * s, gradient2d(dx.xz * s, dy.xz * s)).rgb * a.y
               + wear.sample(wear_sampler, own.xy * s, gradient2d(dx.xy * s, dy.xy * s)).rgb * a.z;
    n = normalize(n);
    float3 view = normalize(g.camera.xyz - p), sun = g.light_from.xyz;
    float light = 0.45 + 0.75 * saturate(0.3 + 0.7 * dot(n, sun));
    c *= 0.90 + 0.20 * w.r;
    float scratch = smoothstep(0.60, 0.76, w.r);
    c = mix(c, c * 1.3 + 0.20 * light, 0.75 * scratch);
    float up = reflect(-view, n).y, fresnel = pow(1.0 - saturate(dot(n, view)), 4.0), facing = saturate(dot(n, normalize(view + sun)));
    float around = 0.20 + 0.25 * smoothstep(-0.7, -0.1, up) + 0.70 * smoothstep(-0.08, 0.12, up) - 0.25 * smoothstep(0.3, 0.95, up);
    float smooth = 1.0 - 0.6 * scratch;
    float shine = (0.035 + 0.55 * fresnel) * around * smooth + 0.65 * pow(facing, 130.0) * smooth + 0.14 * pow(facing, 16.0);
    return c + float3(0.93, 0.97, 1.0) * shine * (1.0 - saturate(c));
}
)MSL";

#define HUD_SAMPLE_SHIFT 2 // 4 samples

#define AS_TEXT_(...) @#__VA_ARGS__
#define AS_TEXT(...) AS_TEXT_(__VA_ARGS__)
#define CASTLE_POOLS_TEXT AS_TEXT(CASTLE_POOLS)

static NSString *const surface_source = @R"MSL(
struct Part {
    packed_float3 tint;
    float size, depth;
    int mapping;
    float round, gloss;
};
struct Material {
    Part parts[2];
    float2 repeat;
    int mode;
    float relief, wetness;
    packed_int2 wrap;
    float time;
    float puddles, mud, soil;
    packed_float3 sky;
    packed_float3 eye, light_from;
    int chosen;
    float metal, rust;
    int cool;
};
struct Layer {
    float3 color;
    float3 slope; // How the height changes along the surface
    float height, hollow, shadow;
};
struct Surface {
    float3 color, shine;
};
// Where to read a texture that is mirrored or ends. The sign is that of the slopes there.
static float2 wrapped(float2 uv, int2 wrap, thread float2 &sign) {
    for (int i = 0; i < 2; i++) {
        if (wrap[i] == 2) {
            uv[i] = clamp(uv[i], 0.002, 0.998);
        } else if (wrap[i] == 1) {
            float k = uv[i] - 2.0 * floor(uv[i] * 0.5);
            sign[i] = k > 1.0 ? -1.0 : 1.0;
            uv[i] = clamp(k > 1.0 ? 2.0 - k : k, 0.002, 0.998);
        }
    }
    return uv;
}
constexpr sampler surface_sampler(filter::linear, mip_filter::linear, address::repeat, max_anisotropy(8));
constexpr sampler height_sampler(filter::linear, mip_filter::linear, address::repeat, max_anisotropy(2));

static float hash(float3 p) {
    p = fract(p * float3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.x + p.y) * p.z);
}
static float noise(float3 p) {
    float3 i = floor(p), f = p - i;
    f = f * f * (3.0 - 2.0 * f);
    float4 a = float4(hash(i), hash(i + float3(1, 0, 0)), hash(i + float3(0, 1, 0)), hash(i + float3(1, 1, 0)));
    float4 b = float4(hash(i + float3(0, 0, 1)), hash(i + float3(1, 0, 1)), hash(i + float3(0, 1, 1)), hash(i + 1.0));
    float4 z = mix(a, b, f.z);
    return mix(mix(z.x, z.y, f.x), mix(z.z, z.w, f.x), f.y);
}

// One projection of the photo. gu and gv are how much uv changes per world unit in each direction.
static Layer sample_layer(sampler filter, texture2d<float> color, texture2d<float> relief, float2 uv, float3 gu, float3 gv, float3 dx, float3 dy,
                          float3 n, float3 view, float3 sun, float depth, float strength, float near, int2 wrap = 0) {
    Layer l;
    float2 sign = 1.0;
    float2 uvdx = float2(dot(gu, dx), dot(gv, dx)), uvdy = float2(dot(gu, dy), dot(gv, dy));
    gradient2d grad(uvdx, uvdy);
    float world_depth = depth * strength / max(length(gu), 1e-6);
    l.shadow = 1.0;

    if (near > 0.0 && strength > 0.0) {
        // Follow the line of sight down until it meets the relief
        float facing = max(dot(n, view), 0.4);
        float3 along = view - n * dot(n, view);
        float2 across = -float2(dot(gu, along), dot(gv, along)) / facing * world_depth * near;
        int steps = int(mix(24.0, 8.0, facing) * (0.4 + 0.6 * near));
        float step = 1.0 / steps, t = 0.0, last = 0.0, gap = 1.0;
        for (int i = 0; i <= steps; i++) {
            t = i * step;
            gap = 1.0 - t - relief.sample(height_sampler, wrapped(uv + across * t, wrap, sign), grad).b;
            if (gap <= 0.0) {
                break;
            }
            last = gap;
        }
        if (gap < 0.0 && t > 0.0) {
            // Closer to where the line really crosses
            float above = t - step, below = t;
            t -= step * gap / (gap - last);
            for (int i = 0; i < 3; i++) {
                gap = 1.0 - t - relief.sample(height_sampler, wrapped(uv + across * t, wrap, sign), grad).b;
                if (gap > 0.0) {
                    above = t;
                } else {
                    below = t;
                }
                t = 0.5 * (above + below);
            }
        }
        uv += across * min(t, 1.0);

        // And from there towards the sun, for the shadows of what sticks out
        float up = dot(n, sun);
        if (up > 0.0) {
            float3 to_sun = sun - n * up;
            float start = relief.sample(height_sampler, wrapped(uv, wrap, sign), grad).b, covered = 0.0;
            float2 path = float2(dot(gu, to_sun), dot(gv, to_sun)) / max(up, 0.35) * world_depth * (1.0 - start);
            for (int i = 1; i <= 6; i++) {
                float k = i / 6.0;
                covered = max(covered, (relief.sample(height_sampler, wrapped(uv + path * k, wrap, sign), grad).b - start - (1.0 - start) * k) * (1.3 - k));
            }
            l.shadow = 1.0 - 0.5 * near * smoothstep(0.02, 0.22, covered) * smoothstep(0.0, 0.2, up); // Not all at once when the sun moves
        }
    }

    float4 r = relief.sample(surface_sampler, wrapped(uv, wrap, sign), grad);
    float3 rn = float3((r.xy * 2.0 - 1.0) * sign, 0.0);
    rn.z = sqrt(max(0.04, 1.0 - dot(rn.xy, rn.xy)));
    l.slope = -(rn.x * normalize(gu) + rn.y * normalize(gv)) / rn.z * strength;
    l.height = r.b;
    l.hollow = mix(1.0, saturate((r.a - 0.2) / 0.8), min(strength, 1.0));
    l.color = color.sample(filter, wrapped(uv, wrap, sign), grad).rgb;
    return l;
}

static void add_layer(thread Layer &sum, Layer l, float w) {
    sum.color += l.color * w;
    sum.slope += l.slope * w;
    sum.height += l.height * w;
    sum.hollow += l.hollow * w;
    sum.shadow += l.shadow * w;
}

static Layer sample_part(sampler filter, constant Part &part, float2 repeat, texture2d<float> color, texture2d<float> relief, float2 uv, float2 uvdx, float2 uvdy,
                         float3 p, float3 dx, float3 dy, float3 n, float3 view, float3 sun, float strength, float near, float patches, int2 wrap) {
    Layer sum = { 0.0, 0.0, 0.0, 0.0, 0.0 };
    float s = 1.0 / part.size;

    if (part.mapping == 0) {
        // Like the original texture. The directions follow from how uv changes on the screen.
        float3 a = cross(dy, n), b = cross(n, dx);
        float det = dot(dx, a);
        det = abs(det) < 1e-9 ? 1e-9 : det;
        float3 gu = (a * uvdx.x + b * uvdy.x) / det * repeat.x, gv = (a * uvdx.y + b * uvdy.y) / det * repeat.y;
        gu += 1e-7;
        gv += 1e-7;
        // In some places, such as beside doors, the original is stretched a lot or changes in one direction only. Just its colors
        // make sense there, with the relief laid over the surface.
        float sizes = dot(gu, gu) + dot(gv, gv), across = length(cross(gu, gv));
        float stretched = smoothstep(3.5, 6.0, (sizes + sqrt(max(sizes * sizes - 4.0 * across * across, 0.0))) / max(2.0 * across, 1e-12));
        sum = sample_layer(filter, color, relief, uv * repeat, gu, gv, dx, dy, n, view, sun, part.depth, strength * (1.0 - stretched), near * (1.0 - stretched), wrap);
        if (stretched > 0.0) {
            float2 sign = 1.0;
            float3 plain = color.sample(filter, wrapped(uv * repeat, wrap, sign), level(log2(float(color.get_width()) / 8.0))).rgb;
            // Rounded, as it must not change from pixel to pixel
            float k = exp2(round(log2(max(length(gu), length(gv)))));
            float3 side = abs(n.y) < 0.98 ? normalize(float3(n.z, 0.0, -n.x)) : float3(1.0, 0.0, 0.0), down = cross(side, n);
            Layer l = sample_layer(filter, color, relief, float2(dot(p, side), dot(p, down)) * k, side * k, down * k, dx, dy, n, view, sun, part.depth, strength * 0.7, near);
            sum.color = mix(sum.color, plain, stretched);
            sum.slope = mix(sum.slope, l.slope, stretched);
            sum.height = mix(sum.height, l.height, stretched);
            sum.hollow = mix(sum.hollow, l.hollow, stretched);
            sum.shadow = mix(sum.shadow, l.shadow, stretched);
        }
    } else if (part.mapping == 1) {
        // Rows of stones are level on walls
        float3 gu = float3(1.0, 0.0, 0.0), gv = float3(0.0, 0.0, 1.0);
        if (abs(n.y) < 0.75) {
            gu = normalize(float3(n.z, 0.0, -n.x));
            gv = float3(0.0, -1.0, 0.0);
        }
        sum = sample_layer(filter, color, relief, float2(dot(p, gu), dot(p, gv)) * s, gu * s, gv * s, dx, dy, n, view, sun, part.depth, strength, near);
    } else {
        // From three sides, so that slopes are not stretched
        float3 w = pow(abs(n), 5.0);
        w /= w.x + w.y + w.z;
        w = max(w - 0.06, 0.0);
        w /= w.x + w.y + w.z;
        for (int i = 0; i < 3; i++) {
            if (w[i] <= 0.0) {
                continue;
            }
            float3 gu = i == 0 ? float3(0, 0, 1) : float3(1, 0, 0), gv = i == 1 ? float3(0, 0, 1) : float3(0, -1, 0);
            float2 at = float2(dot(p, gu), dot(p, gv)) * s;
            Layer l = sample_layer(filter, color, relief, at, gu * s, gv * s, dx, dy, n, view, sun, part.depth, strength, near);
            // Mixed with a larger and turned copy, so that the repetition doesn't show
            float3 gu2 = (gu * 0.8 - gv * 0.6) * 0.37, gv2 = (gu * 0.6 + gv * 0.8) * 0.37;
            Layer far = sample_layer(filter, color, relief, float2(dot(p, gu2), dot(p, gv2)) * s + 0.37, gu2 * s, gv2 * s, dx, dy, n, view, sun,
                                     part.depth, strength, 0.0);
            float mixing = saturate(patches + (far.height - l.height) * 0.6);
            l.color = mix(l.color, far.color, mixing);
            l.slope = mix(l.slope, far.slope, mixing * 0.7);
            l.hollow = mix(l.hollow, far.hollow, mixing);
            add_layer(sum, l, w[i]);
        }
    }
    return sum;
}

// The normal of a surface whose edges are rounded over this width
static float3 rounded_normal(float3 smooth, float3 n, float4 edges, float3 n0, float3 n1, float3 n2, float3 n3, float width) {
    float3 r = length_squared(smooth) > 0.01 ? normalize(smooth) : n;
    float3 neighbors[4] = { n0, n1, n2, n3 };
    for (int i = 0; i < 4; i++) {
        if (length_squared(neighbors[i]) > 0.5) {
            float w = saturate(1.0 - edges[i] / width);
            r = normalize(mix(r, normalize(n + neighbors[i]), w * w));
        }
    }
    return r;
}

// Where rain collects, seen from above: 0 to 1. Must match puddles.c, like the two functions after it.
constant float3 castle_pools[] = { )MSL" CASTLE_POOLS_TEXT @R"MSL( };
static float hollows(float2 p, bool chosen) {
    if (chosen) {
        float deepest = 0.0, uneven = 0.11 * (noise(float3(p.x / 150.0, 11.0, p.y / 150.0)) - 0.5);
        for (float3 pool : castle_pools) {
            deepest = max(deepest, 0.95 - 0.30 * length(p - pool.xy) / pool.z + uneven);
        }
        return deepest;
    }
    return 0.62 * noise(float3(p.x / 460.0, 3.0, p.y / 460.0)) + 0.28 * noise(float3(p.x / 190.0, 11.0, p.y / 190.0)) + 0.10 * noise(float3(p.x / 70.0, 19.0, p.y / 70.0));
}
static float pool_at(float hollow, float up, float puddles, float blur) {
    float edge = 0.86 - 0.20 * puddles;
    return puddles <= 0.0 ? 0.0 : smoothstep(edge - 0.006 - blur, edge + 0.006 + blur, hollow) * smoothstep(0.955, 0.975, up);
}
static float mud_at(float hollow, float up, float mud, float blur) {
    float edge = 0.80 - 0.18 * mud;
    return mud <= 0.0 ? 0.0 : smoothstep(edge - 0.03 - blur, edge + 0.03 + blur, hollow) * smoothstep(0.90, 0.945, up);
}

// Some parts of levels aren't where their vertices say. Where they are and how they are turned follows from how they see
// the camera and the sun, like in draw_grass.
static float2 in_world(float3 p, float3 camera, float3 sun, constant Material &m) {
    float3 from = m.light_from;
    float2 turn = float2(dot(from.xz, sun.xz), from.x * sun.z - from.z * sun.x);
    float size = length(turn);
    turn = size < 0.0001 || (turn.x > 0.0 && abs(turn.y) < 0.002 * size) ? float2(1.0, 0.0) : turn / size;
    float2 d = p.xz - camera.xz;
    return float2(turn.x * d.x + turn.y * d.y, turn.x * d.y - turn.y * d.x) + float3(m.eye).xz;
}

// How raindrops tilt the water
static float2 drops(float2 p, float time) {
    float2 slope = 0.0;
    for (int layer = 0; layer < 2; layer++) {
        float2 q = p / 46.0 + layer * 0.47, cell = floor(q);
        float t = time * 1.4 + hash(float3(cell, layer * 5.0)), turn = floor(t), age = t - turn;
        float2 center = 0.3 + 0.4 * float2(hash(float3(cell, turn)), hash(float3(cell.yx, turn + 40.0)));
        float2 away = (q - cell - center) * 46.0;
        float r = length(away), front = r - age * 15.0;
        slope += away / max(r, 0.5) * sin(front * 1.3) * exp(-front * front * 0.08) * (1.0 - age) * (hash(float3(cell, turn + 80.0)) < 0.5 ? 0.22 : 0.0);
    }
    return slope;
}

// Makes sand look like quicksand: dark, wet and smooth, with folds that flow. The kinds are those of quicksand.h.
static void sink(int kind, thread Layer &l, float2 uv, float3 p, float time) {
    float phase, change, deep = 1.0;
    if (kind == 2) {
        float r = length(p.xz);
        phase = r / 125.0 + time * 0.42 + 1.5 * noise(p / 260.0);
        change = fwidth(r) / 125.0;
        deep = smoothstep(0.0, 430.0, r);
    } else if (kind == 1) {
        phase = 2.6 * noise(float3(p.x / 420.0, time * 0.08, p.z / 420.0)) + 1.0 * noise(float3(p.x / 170.0, time * 0.14 + 40.0, p.z / 170.0));
        change = max(length(dfdx(p)), length(dfdy(p))) / 150.0;
    } else {
        phase = uv.x * 6.0 + 1.5 * noise(p / 260.0);
        change = fwidth(uv.x) * 6.0;
    }
    // Rough lines, stronger in some places than in others, so that they look like sand and not like wood
    phase += 0.30 * noise(p / 52.0) + 0.14 * noise(p / 17.0);
    float seen = saturate(1.6 - change * 3.0) * smoothstep(0.15, 0.75, noise(p / 330.0 + 21.0)), wave = sin(phase * 6.2831853);
    float fold = 0.11 * wave + 0.05 * wave * abs(wave);
    if (kind == 4) {
        l.color *= 1.0 + 0.8 * fold * seen;
        return;
    }
    l.color *= float3(0.56, 0.51, 0.47) * mix(0.60, 1.0, deep) * (1.0 + fold * seen);
    l.slope *= 0.4;
    l.hollow = mix(l.hollow, 1.0, 0.6);
    l.shadow = mix(l.shadow, 1.0, 0.6);
}

// Scratches, dents and rust. Returns how much of it is bare metal.
static float worn_metal(thread Layer &l, constant Material &m, float3 p, float3 n, float3 dx, float3 dy, texture2d<float> wear, texture2d<float> dents) {
    float k = m.metal;
    if (m.cool != 0) {
        k *= 1.0 - smoothstep(0.12, 0.30, (l.color.r - l.color.b) / max(max3(l.color.r, l.color.g, l.color.b), 0.05));
    }
    float3 a = abs(n);
    float3 gu = a.x > max(a.y, a.z) ? float3(0, 0, 1) : float3(1, 0, 0), gv = a.y > max(a.x, a.z) ? float3(0, 0, 1) : float3(0, -1, 0);
    const float s = 1.0 / 260.0;
    float2 at = float2(dot(p, gu), dot(p, gv)) * s;
    gradient2d grad(float2(dot(dx, gu), dot(dx, gv)) * s, float2(dot(dy, gu), dot(dy, gv)) * s);
    float3 w = wear.sample(surface_sampler, at, grad).rgb;
    float2 d = dents.sample(surface_sampler, at, grad).xy * 2.0 - 1.0;
    // Rust begins where water stays: in hollows and at the bottom of stains
    float edge = 1.10 - 0.55 * m.rust, rust = saturate(k * 1.5) * smoothstep(edge - 0.12, edge + 0.16, w.g + 0.16 * (1.0 - l.hollow) + 0.08 * w.b);
    l.color *= mix(1.0, 0.62 + 0.76 * w.r, k);
    l.slope -= (d.x * gu + d.y * gv) * 0.6 * k * min(m.relief, 1.0);
    // As dark as the metal it covers
    l.color = mix(l.color, mix(float3(0.30, 0.15, 0.08), float3(0.62, 0.36, 0.19), w.r) * (0.45 + 0.9 * dot(l.color, float3(0.3, 0.59, 0.11))), 0.72 * rust);
    return k * (1.0 - 0.85 * rust);
}

// How much brighter each color is behind an edge. Must match pack_seam in smooth_edges.c.
static float3 seam_ratio(float seam) {
    uint s = uint(seam + 0.5);
    return exp2((float3(float(s >> 14 & 127u), float(s >> 7 & 127u), float(s & 127u)) / 127.0 - 0.5) * 4.0);
}
// Narrow strips end before the change does, and what comes after them doesn't know about it
static float seam_depth(float seam) {
    const float depths[8] = { 3.0, 6.0, 12.0, 20.0, 28.0, 40.0, 56.0, 1000.0 };
    return depths[uint(seam + 0.5) >> 21 & 7u];
}

// Where two materials meet there would be a straight line. Both sides take on the color in between, up to an uneven distance, and
// end in the same crumbs of stone and earth. All of that follows from the place alone, so it goes on across the edge.
static void hide_seams(thread Layer &l, thread float3 &lit, float3 rounded, float3 average, float4 edges, float4 seams, float3 p, float seen, float width) {
    const float3 grey = float3(0.30, 0.59, 0.11);
    float most = 0.0, crumbs = 0.0, uneven = noise(p / 38.0), small = noise(p / 9.0 + 31.0);
    float3 own = max(average, 0.02), between = own;
    bool grass = own.g > 1.15 * max(own.r, own.b);
    for (int i = 0; i < 4; i++) {
        if (seams[i] <= 0.0) {
            continue;
        }
        float3 other = own * seam_ratio(seams[i]), mean = 0.5 * (own + other);
        // Between green and grey there is no bright green, but earth and moss
        float differs = smoothstep(0.05, 0.26, length(own / dot(own, float3(1.0)) - other / dot(other, float3(1.0))));
        mean = mix(mean, dot(mean, grey) * float3(1.12, 1.0, 0.74), 0.55 * differs) * (1.0 - 0.45 * differs);
        float away = edges[i] + (l.height - 0.5) * 9.0;
        float most_wide = seam_depth(seams[i]);
        float w = 1.0 - smoothstep(0.0, min(width * mix(0.45 + 1.1 * uneven, 0.10 + 0.55 * uneven * uneven + 0.25 * small, differs), max(most_wide - 4.5, 1.0)), away);
        between = mix(between, mean, w);
        most = max(most, w);
        float end = min(2.5 + 15.0 * uneven * uneven + 4.0 * small, 0.7 * most_wide);
        crumbs = max(crumbs, (1.0 - smoothstep(0.35 * end, end, away)) * (grass ? differs : 1.0));
    }
    if (most <= 0.0) {
        return;
    }
    // With the details of this side
    float3 mixed = between * clamp(dot(l.color, grey) / dot(own, grey), 0.0, 2.5);
    l.color = mix(l.color, mixed, smoothstep(0.0, 0.35, most));
    crumbs *= saturate(2.0 - seen / 4.0);
    if (crumbs > 0.0) {
        float3 q = p / 6.5;
        float at = noise(q), fine = noise(p / 2.3 + 5.0), rough = 0.62 * at + 0.38 * mix(0.5, fine, saturate(2.0 - seen / 1.2));
        float3 bumps = float3(noise(q + float3(0.15, 0.0, 0.0)), noise(q + float3(0.0, 0.15, 0.0)), noise(q + float3(0.0, 0.0, 0.15))) - at;
        l.color = mix(l.color, between * (0.62 + 0.70 * rough), 0.88 * crumbs);
        l.slope = mix(l.slope, -bumps * 3.2, 0.85 * crumbs);
        l.hollow = mix(l.hollow, 0.62 + 0.5 * rough, crumbs);
        l.shadow = mix(l.shadow, 1.0, 0.8 * crumbs);
    }
    lit = normalize(mix(lit, rounded, most)); // The change of color contains that of the light already
}

static Surface surface_at(sampler filter, constant Material &m, float4 original, float2 uv, float2 uvdx, float2 uvdy, float3 p, float3 dx, float3 dy, bool bars,
                          float3 n, float3 rounded, float3 lit, float4 edges, float4 seams, float3 camera, float3 sun, // lit is what the original light is made with
                          texture2d<float> color0, texture2d<float> relief0, texture2d<float> color1, texture2d<float> relief1) {
    int quicksand = int(length(n) + 0.5) - 1;
    n = normalize(n);
    float3 view = camera - p;
    float distance = length(view);
    view /= max(distance, 0.001);
    if (dot(n, view) < 0.0) {
        n = -n;
        rounded = -rounded;
        lit = -lit;
    }
    // Walls are seen from further away than the ground
    float near = saturate(1.6 - distance / mix(3000.0, 1800.0, abs(n.y)));
    if (m.mode == 4 || bars) {
        near = 0.0; // Would not fit the shape that is cut out
    }
    if (quicksand > 0 && quicksand < 4) {
        near *= 0.3;
    }
    // Most of the ground is far from any edge
    const float seam_width = m.parts[0].mapping == 2 ? 62.0 : 34.0;
    const bool joins = m.mode < 3 && any(seams > 0.0 && edges < seam_width * 1.55 + 5.0);
    if (joins) {
        // The relief would be cut off along a line
        for (int i = 0; i < 4; i++) {
            near *= seams[i] > 0.0 ? smoothstep(0.0, min(46.0, seam_depth(seams[i])), edges[i]) : 1.0;
        }
    }
    float large = noise(p / 1100.0), small = noise(p / 310.0 + 7.0);
    float patches = 0.2 + 0.45 * smoothstep(0.3, 0.7, small) + 0.2 * saturate(distance / 6000.0);

    float green = 1.0;
    if (m.mode == 2) {
        green = (original.g - original.r * 1.15) * 7.0 + 0.5;
    }
    Layer l = { 0.0, 0.0, 0.0, 0.0, 0.0 };
    if (green > -0.6) {
        l = sample_part(filter, m.parts[0], m.repeat, color0, relief0, uv, uvdx, uvdy, p, dx, dy, n, view, sun, m.relief, near, patches, m.wrap);
        l.color *= m.parts[0].tint;
    }
    if (m.mode == 2 && green < 1.6) {
        Layer other = sample_part(filter, m.parts[1], m.repeat, color1, relief1, uv, uvdx, uvdy, p, dx, dy, n, view, sun, m.relief, near, patches, 0);
        other.color *= m.parts[1].tint;
        if (green > -0.6) {
            // The relief decides where the grass ends
            float k = smoothstep(0.35, 0.65, green + (l.height - other.height) * 0.9);
            l = { mix(other.color, l.color, k), mix(other.slope, l.slope, k), mix(other.height, l.height, k),
                  mix(other.hollow, l.hollow, k), mix(other.shadow, l.shadow, k) };
        } else {
            l = other;
        }
    }

    float metal = m.metal > 0.0 ? worn_metal(l, m, p, n, dx, dy, color1, relief1) : 0.0;

    if (quicksand > 0) {
        sink(quicksand, l, uv, p, m.time);
    }

    if (joins) {
        const bool second = m.mode == 2 && green < 0.5;
        float3 average = second ? color1.sample(filter, float2(0.5), level(float(color1.get_num_mip_levels()) - 2.0)).rgb * m.parts[1].tint
                                : color0.sample(filter, float2(0.5), level(float(color0.get_num_mip_levels()) - 2.0)).rgb * m.parts[0].tint;
        hide_seams(l, lit, rounded, average, edges, seams, p, max(length(dx), length(dy)), seam_width);
    }

    float pool = 0.0, mud = 0.0;
    float2 place = 0.0;
    float level = n.y; // Not the rounded one, which is far off where lawns are made of few large triangles
    if ((m.puddles > 0.0 || m.mud > 0.0) && level > 0.90 && !bars) {
        place = in_world(p, camera, sun, m);
        float hollow = hollows(place, m.chosen != 0), blur = 0.0022 * max(length(dx), length(dy));
        // Stones and grass stick out of the edge
        pool = pool_at(hollow - (l.height - 0.5) * 0.03, level, m.puddles, blur);
        mud = mud_at(hollow + (l.height - 0.5) * 0.05, level, m.mud, blur) * m.soil * (m.mode == 2 ? saturate(green + 0.6) * 0.4 + 0.6 : 1.0);
        float edge = 0.86 - 0.20 * m.puddles;
        l.color *= 1.0 - 0.24 * smoothstep(edge - 0.07, edge, hollow) * smoothstep(0.95, 0.985, level) * saturate(m.puddles * 5.0);
        if (mud > 0.0) {
            // Lumps, with more water in between while it's fresh
            float2 q = place / 21.0;
            float at = noise(float3(q.x, 5.0, q.y)) + 0.45 * noise(float3(q.x * 2.7, 8.0, q.y * 2.7));
            float x = noise(float3(q.x + 0.12, 5.0, q.y)) + 0.45 * noise(float3(q.x * 2.7 + 0.32, 8.0, q.y * 2.7));
            float z = noise(float3(q.x, 5.0, q.y + 0.12)) + 0.45 * noise(float3(q.x * 2.7, 8.0, q.y * 2.7 + 0.32));
            float3 bumps = float3(x - at, 0.0, z - at) * 2.1 * saturate(1.4 - distance / 2600.0);
            float bright = dot(l.color, float3(0.3, 0.59, 0.11));
            float3 earth = mix(float3(0.23, 0.145, 0.075), float3(0.40, 0.275, 0.165), saturate(at * 0.55 + 0.25 * large)) * (0.80 + 0.55 * bright);
            earth *= mix(1.22, 0.92, saturate(m.mud * 1.3)); // Lighter when it dries
            l.color = mix(l.color, earth, 0.95 * mud);
            l.slope = mix(l.slope, bumps, 0.85 * mud);
            l.hollow = mix(l.hollow, 0.55 + 0.35 * at, mud);
            l.shadow = mix(l.shadow, 1.0, mud);
        }
        l.color *= 1.0 - 0.34 * pool;
        l.slope *= 1.0 - 0.9 * pool;
        l.shadow = mix(l.shadow, 1.0, 0.7 * pool);
    }

    Surface out;
    out.color = l.color;
    if (m.mode == 1) {
        out.color *= mix(original.rgb, float3(dot(original.rgb, float3(0.3, 0.59, 0.11))), mud);
    }
    // Images already have the right light and dark places
    out.color *= m.mode >= 3 ? 1.0 : m.parts[0].mapping == 2 ? 0.82 + 0.24 * large + 0.12 * small : 0.9 + 0.13 * large + 0.07 * small;

    // The levels have their own light, so only the difference that the relief makes is added
    float3 slope = l.slope - rounded * dot(l.slope, rounded);
    float3 bumped = normalize(rounded - slope);
    float flat_light = 0.5 + 0.5 * dot(lit, sun), light = 0.5 + 0.5 * dot(bumped, sun);
    float relative = clamp((0.12 + light * light) / (0.12 + flat_light * flat_light), 0.35, 1.5);
    out.color *= relative * mix(0.45, 1.06, l.hollow) * l.shadow;

    out.shine = 0.0;
    if (metal > 0.0) {
        // Dark ground, a bright horizon and the sky, as blurred as rough metal shows them
        float3 mirrored = reflect(-view, bumped);
        float up = mirrored.y + 0.30 * (noise(mirrored * 2.6 + p / 700.0) - 0.5);
        float around = 0.26 + 0.34 * smoothstep(-0.7, -0.08, up) + 0.62 * smoothstep(-0.10, 0.14, up) - 0.34 * smoothstep(0.25, 0.95, up);
        float3 own = out.color / max(max3(out.color.r, out.color.g, out.color.b), 0.1);
        out.color *= mix(1.0, 0.42 + 0.95 * around, metal);
        float glancing = pow(1.0 - saturate(dot(bumped, view)), 4.0), facing = saturate(dot(bumped, normalize(view + sun)));
        out.shine = metal * l.hollow * (0.42 * pow(facing, 70.0) + 0.12 * pow(facing, 12.0) + 0.20 * glancing * around) * mix(float3(1.0), own, 0.55);
    }
    if (m.parts[0].gloss > 0.0) {
        float3 halfway = normalize(view + sun);
        float glancing = pow(1.0 - saturate(dot(bumped, view)), 4.0);
        out.shine = m.parts[0].gloss * l.hollow * (0.5 * pow(saturate(dot(bumped, halfway)), 50.0) + 0.22 * glancing) * float3(1.0, 0.98, 0.94);
    }
    if (m.wetness > 0.0) {
        // Rain makes the ground darker and shiny
        float wet = m.wetness * smoothstep(0.2, 0.8, n.y);
        out.color *= 1.0 - 0.16 * wet;
        float3 halfway = normalize(view + sun);
        float glancing = pow(1.0 - saturate(dot(bumped, view)), 4.0);
        out.shine += wet * (0.35 * pow(saturate(dot(bumped, halfway)), 40.0) + 0.22 * glancing * (1.0 - 0.7 * l.height)) * float3(0.85, 0.92, 1.0);
    }
    if (mud > 0.0) {
        float3 halfway = normalize(view + sun);
        out.shine += mud * saturate(m.mud * 1.6 - 0.3) * (0.20 * pow(saturate(dot(bumped, halfway)), 34.0) + 0.16 * pow(1.0 - saturate(dot(bumped, view)), 3.0)) * float3(m.sky);
    }
    if (pool > 0.0) {
        // Still water, which mirrors the sky
        float2 tilt = 0.012 * (float2(noise(float3(place / 34.0, m.time * 0.7)), noise(float3(place.yx / 34.0, m.time * 0.7 + 9.0))) - 0.5);
        if (m.wetness > 0.0) {
            tilt += drops(place, m.time) * m.wetness * saturate(1.5 - distance / 1500.0);
        }
        float3 flat = normalize(float3(-tilt.x, 1.0, -tilt.y)), up = reflect(-view, flat);
        float mirrored = 0.30 + 0.66 * pow(1.0 - saturate(dot(flat, view)), 1.9);
        float2 above = up.xz / max(up.y, 0.12);
        float3 sky = float3(m.sky) * mix(1.70, 0.95, smoothstep(0.0, 0.65, up.y)) * (0.76 + 0.48 * noise(float3(above * 1.7, m.time * 0.03)));
        float glint = pow(saturate(dot(flat, normalize(view + sun))), 260.0) * (1.0 - 0.8 * m.wetness);
        out.color *= 1.0 - mirrored * pool;
        out.shine = mix(out.shine, sky * mirrored + glint, pool);
    }
    return out;
}
)MSL";

/* Water */

// Must match struct Water in water_source
struct WaterUniforms {
    float near, far, tan_half_fov, aspect;
    float axes[3][4];
    float sky[4];
    float time, wetness, open_sky, wind;
    float light[4]; // Of the time of day
};

static NSString *const waves_source = @R"MSL(
// Noise from -1 to 1 and how it changes along x and y
static float water_hash(float2 p) {
    float3 q = fract(float3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
static float3 water_noise(float2 p) {
    float2 i = floor(p), f = p - i;
    float2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0), du = 30.0 * f * f * (f * (f - 2.0) + 1.0);
    float a = water_hash(i), b = water_hash(i + float2(1, 0)), c = water_hash(i + float2(0, 1)), d = water_hash(i + 1.0);
    float k = a - b - c + d;
    return float3(a + (b - a) * u.x + (c - a) * u.y + k * u.x * u.y, du * (float2(b - a, c - a) + k * u.yx)) * 2.0 - float3(1, 0, 0);
}
// The net of light that waves throw on the ground
static float caustics(float2 p, float time) {
    float2 q = p / 150.0;
    q += 0.35 * water_noise(q * 0.7 + time * 0.13).yz;
    float a = abs(water_noise(q + float2(time * 0.21, time * 0.11)).x), b = abs(water_noise(q * 1.37 + float2(-time * 0.17, time * 0.19) + 5.0).x);
    return pow(saturate(1.0 - 1.6 * min(a, b) - 0.5 * max(a, b)), 3.0);
}
)MSL";

static NSString *const water_source = @R"MSL(
struct Water {
    float near, far, tan_half_fov, aspect;
    float4 axes[3]; // Of the world, with z away from the camera
    float4 sky;
    float time, wetness, open_sky, wind;
    float4 light;
};
constexpr sampler scene_sampler(filter::linear, address::clamp_to_edge);

static float behind_z(depth2d<float> depth, float2 uv, constant Water &w) {
    uint2 size = uint2(depth.get_width(), depth.get_height());
    float d = depth.read(min(uint2(saturate(uv) * float2(size)), size - 1));
    return d >= 1.0 ? 1e6 : w.near * w.far / (w.far - d * (w.far - w.near));
}
static float coarse_z(texture2d<float> depth, float2 uv, constant Water &w) {
    float d = depth.read(uint2(saturate(uv) * float2(depth.get_width() - 1, depth.get_height() - 1))).r;
    return d >= 1.0 ? 1e6 : w.near * w.far / (w.far - d * (w.far - w.near));
}
static float3 seen(float3 v, constant Water &w) {
    return w.axes[0].xyz * v.x + w.axes[1].xyz * v.y + w.axes[2].xyz * v.z;
}
static float2 on_screen(float3 v, constant Water &w) {
    return float2(0.5, 0.5) + float2(0.5, -0.5) * v.xy / (max(v.z, 1.0) * w.tan_half_fov * float2(w.aspect, 1.0));
}

// How the height of the water changes along x and z
static float2 wave_slope(float2 p, float footprint, constant Water &w) {
    const float sizes[5] = { 640.0, 300.0, 145.0, 70.0, 33.0 }, steepness[5] = { 0.030, 0.034, 0.034, 0.030, 0.022 };
    float2 slope = 0.0;
    float storm = 1.0 + 0.8 * w.wetness + 0.9 * smoothstep(0.2, 0.8, w.wind);
    for (int i = 0; i < 5; i++) {
        float fade = saturate(1.6 - footprint * 4.0 / sizes[i]);
        if (fade <= 0.0) {
            continue;
        }
        // Two layers that move across each other. Large waves are faster.
        float speed = w.time * 9.0 * sqrt(sizes[i]) / sizes[i], angle = i * 1.9;
        float2 dir = float2(cos(angle), sin(angle)), across = float2(-dir.y, dir.x);
        float2 q = p / sizes[i];
        float2 a = water_noise(q + dir * speed + i * 7.3).yz;
        float2 b = i > 3 ? a * 0.4 : water_noise(q * 1.23 - (dir * 0.6 + across * 0.8) * speed + i * 3.1 + 50.0).yz;
        slope += (a + b) * steepness[i] * fade * storm;
    }
    if (w.wetness > 0.0) {
        // Rings around raindrops
        float fade = saturate(1.5 - footprint / 5.0) * w.wetness;
        for (int layer = 0; layer < 2 && fade > 0.0; layer++) {
            float2 q = p / 62.0 + layer * 0.47, cell = floor(q);
            float start = water_hash(cell + layer * 31.0), t = w.time * 1.3 + start, turn = floor(t), age = t - turn;
            float2 center = 0.3 + 0.4 * float2(water_hash(cell + turn * 7.0), water_hash(cell.yx + turn * 13.0 + 3.0));
            float2 away = (q - cell - center) * 62.0;
            float r = length(away), front = r - age * 19.0;
            slope += away / max(r, 0.5) * sin(front * 1.1) * exp(-front * front * 0.06) * (1.0 - age) * (water_hash(cell + turn * 3.0 + 11.0) < 0.45 ? 0.17 : 0.0) * fade;
        }
    }
    return slope;
}

// What the surface mirrors: the scene where it is on the screen, the sky elsewhere
static float3 reflection(float3 from, float3 dir, float dither, texture2d<float> behind, depth2d<float> depth, texture2d<float> coarse, constant Water &w) {
    float up = dot(dir, w.axes[1].xyz);
    // The sky is brighter near the horizon
    float3 sky = w.sky.rgb * (w.open_sky > 0.0 ? mix(1.05, 0.72, saturate(up)) : 1.0);
    float t = 0.0, step = 16.0 + from.z * 0.02;
    for (int i = 0; i < 15; i++) {
        float before = t;
        t += step * (i == 0 ? 0.3 + dither : 1.0);
        float3 at = from + dir * t;
        float2 uv = on_screen(at, w);
        if (at.z < w.near || any(uv < 0.0) || any(uv > 1.0)) {
            break;
        }
        float z = coarse_z(coarse, uv, w);
        if (at.z > z && at.z - z < step * 2.0 + 25.0) {
            float a = before, b = t;
            for (int k = 0; k < 5; k++) {
                float m = 0.5 * (a + b);
                float3 mid = from + dir * m;
                if (mid.z > behind_z(depth, on_screen(mid, w), w)) {
                    b = m;
                } else {
                    a = m;
                }
            }
            uv = on_screen(from + dir * b, w);
            float2 edge = smoothstep(0.0, 0.08, uv) * smoothstep(0.0, 0.08, 1.0 - uv);
            return mix(sky, behind.sample(scene_sampler, uv, level(0.0)).rgb, edge.x * edge.y);
        }
        step *= 1.45;
    }
    if (dir.z > 0.05) {
        float2 uv = on_screen(dir * 1000.0, w);
        float2 edge = smoothstep(0.0, 0.1, uv) * smoothstep(0.0, 0.1, 1.0 - uv);
        float visible = edge.x * edge.y;
        if (visible > 0.0 && behind_z(depth, uv, w) > w.far) {
            sky = mix(sky, behind.sample(scene_sampler, uv, level(0.0)).rgb, visible);
        }
    }
    return sky;
}

// Noise that repeats after a whole number of units in y
static float flow_noise(float2 p, float period) {
    float2 i = floor(p), f = p - i;
    f = f * f * (3.0 - 2.0 * f);
    float y0 = i.y - period * floor(i.y / period), y1 = i.y + 1.0 - period * floor((i.y + 1.0) / period);
    return mix(mix(water_hash(float2(i.x, y0)), water_hash(float2(i.x + 1.0, y0)), f.x),
               mix(water_hash(float2(i.x, y1)), water_hash(float2(i.x + 1.0, y1)), f.x), f.y);
}

// The alpha is how much of the ground is seen through the water, for the effects that are added to it later
static float4 water_color(texture2d<float> pattern, sampler pattern_sampler, float2 uv, float3 shade, float2 pixel, float3 p, float3 n,
                          float3 camera, float3 sun, texture2d<float> behind, depth2d<float> depth, texture2d<float> coarse, constant Water &w) {
    float3 to = p - camera;
    float distance = length(to);
    float3 view = -to / max(distance, 0.001);
    float footprint = max(length(dfdx(p)), length(dfdy(p)));
    float dither = fract(52.9829189 * fract(dot(floor(pixel), float2(0.06711056, 0.00583715))));
    if (dot(n, view) < 0.0) {
        n = -n;
    }

    // The color comes from the original
    float3 body = 0.0;
    if (pattern.get_num_mip_levels() > 1) {
        body = pattern.sample(pattern_sampler, uv, level(16.0)).rgb;
    } else {
        for (int i = 0; i < 16; i++) {
            body += pattern.sample(pattern_sampler, (float2(i % 4, i / 4) + 0.5) / 4.0, level(0.0)).rgb / 16.0;
        }
    }
    body *= shade;

    float3 from = seen(to, w);
    float2 here = pixel / float2(depth.get_width(), depth.get_height());
    float surface_z = max(from.z, 1.0), ground_z = behind_z(depth, here, w);
    // The effects give the scene the light of the time of day, except where they find the sky
    bool in_sky = ground_z > w.far;
    float steep = 1.0 - smoothstep(0.45, 0.8, abs(n.y));
    float2 slope = wave_slope(p.xz, footprint, w);

    // The ground is seen a little out of place
    float room = min((ground_z / surface_z - 1.0) * distance, 100.0);
    float2 bend = seen(float3(slope.x, 0.0, slope.y), w).xy * room * 0.9 / (surface_z * w.tan_half_fov) * float2(0.5 / w.aspect, -0.5);
    float2 there = here + clamp(bend, -0.03, 0.03);
    float bent_z = behind_z(depth, there, w);
    if (bent_z > surface_z) {
        ground_z = bent_z;
    } else {
        there = here; // Something in front of the water
    }
    float3 ground_color = behind.sample(scene_sampler, there, level(0.0)).rgb;
    if (ground_z > w.far) {
        ground_color /= max(w.light.rgb, 0.1); // It has it already
    }
    float thickness = max(ground_z / surface_z - 1.0, 0.0) * distance;
    float3 ground = p + to * max(ground_z / surface_z - 1.0, 0.0);
    float deep = abs(p.y - ground.y);

    float3 result = 0.0;
    float seen_ground = 1.0;
    if (steep < 1.0) {
        bool below = n.y < 0.0;
        float3 bumped = normalize(float3(-slope.x, 1.0, -slope.y)) * (below ? -1.0 : 1.0);
        float facing = saturate(dot(bumped, view));

        if (below) {
            // From under water, the world above is only seen when looking up steeply
            float window = smoothstep(0.35, 0.72, facing);
            float glitter = smoothstep(0.02, 0.16, slope.x + slope.y);
            result = mix(body * 0.75, ground_color * mix(float3(1.0), body / max(max(body.r, max(body.g, body.b)), 0.01), 0.35), 0.15 + 0.7 * window);
            result += glitter * (0.10 + 0.22 * window) * (0.5 + body);
            seen_ground = 0.15 + 0.7 * window;
        } else {
            float light = 0.86 + 0.3 * (dot(bumped, sun) - sun.y);
            float3 hue = body / max(max(body.r, max(body.g, body.b)), 0.01);
            float sunlight = w.open_sky * (1.0 - 0.85 * w.wetness);
            ground_color *= 1.0 + caustics(ground.xz + sun.xz * deep * 0.6, w.time) * (0.25 + 0.65 * sunlight) * smoothstep(4.0, 60.0, deep) * exp(-deep / 420.0)
                                      * saturate(1.5 - footprint / 40.0);
            float3 through = exp(-thickness * (1.12 - hue) / 420.0);
            float murky = 1.0 - exp(-thickness / 620.0);
            float detail = dot(pattern.sample(pattern_sampler, uv).rgb * shade - body, float3(0.33));
            result = mix(ground_color * through, body * light + detail * 0.35, murky);
            seen_ground = 1.0 - murky;

            // Waves that are too small to see still make the mirror less perfect far away
            float3 mirror = normalize(float3(-slope.x * 0.7, 1.0, -slope.y * 0.7));
            float3 dir = reflect(-view, mirror);
            dir.y = max(dir.y, 0.02);
            float fresnel = 0.03 + 0.97 * pow(1.0 - saturate(dot(mirror, view)), 5.0);
            fresnel = min(fresnel, 0.72) * smoothstep(0.0, 25.0, thickness);
            if (fresnel > 0.01) {
                // From above so little is mirrored that the color of the sky will do
                float3 mirrored = w.sky.rgb * (w.open_sky > 0.0 ? mix(1.05, 0.72, saturate(dir.y)) : 1.0);
                float exact = smoothstep(0.035, 0.065, fresnel);
                if (exact > 0.0) {
                    mirrored = mix(mirrored, reflection(from, normalize(seen(dir, w)), dither, behind, depth, coarse, w), exact);
                }
                result = mix(result, mirrored, fresnel);
                seen_ground *= 1.0 - fresnel;
            }

            float3 glint = reflect(-view, bumped);
            float shine = pow(saturate(dot(glint, sun)), 220.0) * mix(1.1, 0.35, smoothstep(0.15, 0.6, max(w.wind, w.wetness))) + pow(saturate(dot(glint, sun)), 24.0) * 0.10;
            result += shine * sunlight * float3(1.0, 0.96, 0.86);

            // Foam where it meets the shore and whatever stands in it
            float2 q = p.xz / 46.0;
            float bubbles = 0.5 + 0.5 * water_noise(q + slope * 3.0 + w.time * 0.18).x, fine = 0.5 + 0.5 * water_noise(q * 3.1 - w.time * 0.25).x;
            float swell = 0.5 + 0.5 * sin(w.time * 1.1 + 3.0 * water_noise(p.xz / 420.0).x);
            float reach = 9.0 + 16.0 * swell;
            float foam = smoothstep(1.0, 0.25, min(deep, thickness * 0.6) / reach + 0.75 * bubbles) * (0.55 + 0.45 * fine);
            result = mix(result, float3(0.93, 0.97, 1.0) * (0.55 + 0.4 * max(w.open_sky, shade.g * 0.5)), foam * 0.5 * saturate(1.5 - footprint / 30.0));
            float far_foam = saturate(1.6 - footprint / 34.0);
            if (w.wind > 0.22 && far_foam > 0.0) {
                // The wind breaks the highest waves into thin streaks of foam
                float2 blow = float2(0.94, 0.34), s = float2(dot(p.xz, blow), dot(p.xz, float2(-blow.y, blow.x)));
                s += slope * 90.0;
                float crest = water_noise(float2(s.x / 210.0 - w.time * 0.5, s.y / 420.0)).x;
                if (crest > 0.12) {
                    float2 t = float2(s.x / 58.0 - w.time * 0.6, s.y / 13.0);
                    float torn = water_noise(t).x * 0.6 + water_noise(float2(t.x * 1.6 + t.y * 0.9, t.y * 1.7 - t.x * 0.7) + 3.0).x * 0.4;
                    float white = smoothstep(0.12, 0.65, crest) * smoothstep(-0.05, 0.65, torn) * smoothstep(20.0, 120.0, deep) * smoothstep(0.22, 0.6, w.wind);
                    result = mix(result, float3(0.90, 0.95, 0.98) * (0.45 + 0.45 * shade.g), white * 0.42 * far_foam);
                }
            }
        }
    }
    if (steep > 0.0) {
        // Falling water. The game moves the texture along x.
        float2 q = float2(uv.y, uv.x);
        float wide = flow_noise(q * float2(7.0, 3.0), 3.0), thin = flow_noise(q * float2(26.0, 5.0) + float2(4.0, 0.0), 5.0);
        float drops = flow_noise(q * float2(61.0, 19.0), 19.0);
        float white = smoothstep(0.42, 0.95, 0.5 * wide + 0.38 * thin + 0.26 * drops);
        float3 falling = mix(ground_color, body * (0.75 + 0.5 * thin), 0.78);
        falling = mix(falling, float3(0.92, 0.96, 1.0) * (0.5 + 0.5 * shade), 0.18 + 0.72 * white);
        result = mix(result, falling, steep);
        seen_ground = mix(seen_ground, 0.2, steep);
    }
    if (in_sky) {
        result = min(result, 1.0) * w.light.rgb;
    }
    return float4(result, clamp(seen_ground, 0.06, 0.94)); // 0 and 1 are for what is not water
}
)MSL";

/* Shader generation */

// Expression for one color combiner item, as a float3 (rgb) or a float (alpha)
static NSString *item_expr(uint8_t item, bool alpha) {
    switch (item) {
        case SHADER_INPUT_1:
        case SHADER_INPUT_2:
        case SHADER_INPUT_3:
        case SHADER_INPUT_4:
            return [NSString stringWithFormat:@"in.input%d.%s", item - SHADER_INPUT_1 + 1, alpha ? "a" : "rgb"];
        case SHADER_TEXEL0:
            return alpha ? @"tex0.a" : @"tex0.rgb";
        case SHADER_TEXEL0A:
            return alpha ? @"tex0.a" : @"float3(tex0.a)";
        case SHADER_TEXEL1:
            return alpha ? @"tex1.a" : @"tex1.rgb";
        default:
            return alpha ? @"0.0" : @"float3(0.0)";
    }
}

// (a - b) * c + d
static NSString *formula_expr(const struct CCFeatures *cc, int i) {
    bool alpha = i == 1;
    NSString *a = item_expr(cc->c[i][0], alpha);
    NSString *b = item_expr(cc->c[i][1], alpha);
    NSString *c = item_expr(cc->c[i][2], alpha);
    NSString *d = item_expr(cc->c[i][3], alpha);

    if (cc->do_single[i]) {
        return d;
    } else if (cc->do_multiply[i]) {
        return [NSString stringWithFormat:@"%@ * %@", a, c];
    } else if (cc->do_mix[i]) {
        return [NSString stringWithFormat:@"mix(%@, %@, %@)", b, a, c];
    }
    return [NSString stringWithFormat:@"(%@ - %@) * %@ + %@", a, b, c, d];
}

/* Bars */

#include "gfx_metal_bars.h"

// Makes a box around each triangle, as thick as the thickest bar
static NSString *bars_vertex_source(const struct CCFeatures *cc, NSString *copies) {
    NSMutableString *s = [NSMutableString string], *reads = [NSMutableString string];
    int at = 4;
    [reads appendFormat:@"in.uv = float2(d[%d], d[%d]);\n", at, at + 1];
    at += 2;
    if (cc->opt_fog) {
        [reads appendFormat:@"in.fog = float4(d[%d], d[%d], d[%d], d[%d]);\n", at, at + 1, at + 2, at + 3];
        at += 4;
    }
    for (int i = 1; i <= cc->num_inputs; i++) {
        [reads appendFormat:cc->opt_alpha ? @"in.input%d = float4(d[%d], d[%d], d[%d], d[%d]);\n" : @"in.input%d = float4(d[%d], d[%d], d[%d], 1.0);\n", i, at, at + 1, at + 2, at + 3];
        at += cc->opt_alpha ? 4 : 3;
    }
    const int surface = at;
    const char *names[] = { "surface", "smooth", "normal", "camera", "sun", "neighbor0", "neighbor1", "neighbor2", "neighbor3" };
    for (int i = 0; i < 9; i++, at += 3) {
        [reads appendFormat:@"in.%s = float3(d[%d], d[%d], d[%d]);\n", names[i], at, at + 1, at + 2];
    }
    [reads appendString:@"in.edges = 0.0;\nin.seams = 0.0;\n"];
    at += 8;
    [s appendFormat:@"constant uint STRIDE = %d, SURFACE = %d;\n", at, surface];
    [s appendFormat:@"static VertexIn read_vertex(const device float *d) {\nVertexIn in;\nin.position = float4(d[0], d[1], d[2], d[3]);\n%@return in;\n}\n", reads];
    [s appendFormat:@"vertex Varyings vertex_main(uint k [[vertex_id]], uint instance [[instance_id]], const device float *data [[buffer(0)]], constant Bars &bars [[buffer(1)]]) {\n"
        "float3 p[3], v[3];\nfloat2 uv[3];\n"
        "for (uint i = 0; i < 3; i++) {\n"
        "    const device float *d = data + (instance * 3 + i) * STRIDE;\n"
        "    p[i] = float3(d[SURFACE], d[SURFACE + 1], d[SURFACE + 2]);\n"
        "    v[i] = float3(d[0] * bars.tan_half_fov * bars.aspect, d[1] * bars.tan_half_fov, d[3]);\n" // As seen by the camera
        "    uv[i] = float2(d[4], d[5]);\n"
        "}\n"
        "float3 a = p[1] - p[0], b = p[2] - p[0], n = cross(a, b);\n"
        "float area = max(length(n), 0.0001);\nn /= area;\n"
        "float3 across = cross(b, n) / area, along = cross(n, a) / area;\n"
        "float2 da = uv[1] - uv[0], db = uv[2] - uv[0];\n"
        "Varyings out;\n"
        "out.gu = across * da.x + along * db.x, out.gv = across * da.y + along * db.y;\n"
        "out.scale = min(1.0 / (length(out.gu) * bars.size.x), 1.0 / (length(out.gv) * bars.size.y));\n"
        "out.thick = min(bars.thickest * out.scale, 16.0);\n"
        // The axes of the camera are mirrored
        "float3 vn = -normalize(cross(v[1] - v[0], v[2] - v[0])) * length(v[1] - v[0]) / max(length(a), 0.0001);\n"
        "uint corner = k %% 3;\nfloat side = k < 3 ? 1.0 : -1.0;\nfloat3 out_of = n * side, on = p[0] + n * side * out.thick;\n"
        "if (k >= 6) {\n"
        "    uint edge = (k - 6) / 6, q = (k - 6) %% 6, next = (edge + 1) %% 3;\n"
        "    corner = q == 1 || q == 4 || q == 5 ? next : edge;\n"
        "    side = q == 2 || q == 3 || q == 5 ? 1.0 : -1.0;\n"
        "    out_of = cross(p[next] - p[edge], n), on = p[edge];\n"
        "}\n"
        "VertexIn in = read_vertex(data + (instance * 3 + corner) * STRIDE);\n%@"
        "out.surface = p[corner] + n * side * out.thick;\n"
        "out.p0 = p[0], out.p1 = p[1], out.p2 = p[2], out.plane = n;\n"
        "float3 at = v[corner] + vn * side * out.thick;\n"
        "out.away = at.z;\n"
        "out.position = float4(at.x / (bars.tan_half_fov * bars.aspect), at.y / bars.tan_half_fov, bars.far * (at.z - bars.near) / (bars.far - bars.near), at.z);\n"
        "if (dot(out_of, in.camera - on) <= 0.0) out.position = float4(2.0, 2.0, 2.0, 1.0);\n" // Only the sides that the line of sight comes in through
        "return out;\n}\n", copies];
    return s;
}

static NSString *shader_source(const struct CCFeatures *cc, enum SurfaceKind kind) {
    bool bars = kind == KIND_BARS, material = kind == KIND_MATERIAL || bars, water = kind == KIND_WATER, treasure = kind == KIND_TREASURE, paint = kind == KIND_PAINTED, player = kind == KIND_PLAYER || treasure || paint;
    bool use_texture = cc->used_textures[0] || cc->used_textures[1];
    bool noise = cc->opt_alpha && cc->opt_noise;
    NSMutableString *s = [NSMutableString string];
    NSMutableString *copies = [NSMutableString string];

    [s appendString:@"#include <metal_stdlib>\nusing namespace metal;\n"
                     "struct FrameUniforms { int frame_count; int window_height; };\n"];
    if (material) {
        [s appendString:surface_source];
        [s appendString:bars ? bars_source : @""];
    } else if (player) {
        [s appendString:treasure ? treasure_source : paint ? paint_source : player_source];
    } else if (water) {
        [s appendString:waves_source];
        [s appendString:water_source];
    }

    // Vertex attributes and what is interpolated from them. Inputs without alpha read it as 1.
    NSMutableString *varyings = [NSMutableString string];
    int attr = 1;
    if (use_texture) {
        [varyings appendFormat:@"float2 uv [[attribute(%d)]];\n", attr++];
        [copies appendString:@"out.uv = in.uv;\n"];
    }
    if (cc->opt_fog) {
        [varyings appendFormat:@"float4 fog [[attribute(%d)]];\n", attr++];
        [copies appendString:@"out.fog = in.fog;\n"];
    }
    for (int i = 1; i <= cc->num_inputs; i++) {
        [varyings appendFormat:@"float4 input%d [[attribute(%d)]];\n", i, attr++];
        [copies appendFormat:@"out.input%d = in.input%d;\n", i, i];
    }
    if (material || water || player) {
        const char *names[] = { "surface", "smooth", "normal", "camera", "sun", "neighbor0", "neighbor1", "neighbor2", "neighbor3" };
        for (int i = 0; i < 9; i++) {
            [varyings appendFormat:@"float3 %s [[attribute(%d)]]%s;\n", names[i], attr++, i > 1 && !(player && i == 5) ? " [[flat]]" : ""];
            [copies appendFormat:@"out.%s = in.%s;\n", names[i], names[i]];
        }
        [varyings appendFormat:@"float4 edges [[attribute(%d)]];\n", attr++];
        [varyings appendFormat:@"float4 seams [[attribute(%d)]] [[flat]];\n", attr++];
        [copies appendString:@"out.edges = in.edges;\nout.seams = in.seams;\n"];
    }
    [s appendFormat:@"struct VertexIn {\nfloat4 position [[attribute(0)]];\n%@};\n",
                    [varyings stringByReplacingOccurrencesOfString:@" [[flat]]" withString:@""]];

    NSString *plain = [[NSRegularExpression regularExpressionWithPattern:@" \\[\\[attribute\\(\\d+\\)\\]\\]" options:0 error:nil]
        stringByReplacingMatchesInString:varyings options:0 range:NSMakeRange(0, varyings.length) withTemplate:@""];
    if (material && !bars) {
        // Decided for whole triangles: between corners that point in different directions the normal gets shorter
        [copies appendString:@"out.lit = length_squared(in.smooth) > 2.0 ? 1.0 : 0.0;\n"];
    }
    [s appendFormat:@"struct Varyings {\nfloat4 position [[position]];\n%@%@};\n", plain,
                    material && !bars ? @"float lit [[flat]];\n" : bars ? @"float away;\nfloat3 p0 [[flat]], p1 [[flat]], p2 [[flat]], plane [[flat]], gu [[flat]], gv [[flat]];\nfloat scale [[flat]], thick [[flat]];\n" : @""];

    if (bars) {
        [s appendString:bars_vertex_source(cc, copies)];
    } else {
        [s appendFormat:@"vertex Varyings vertex_main(VertexIn in [[stage_in]]) {\n"
                         "Varyings out;\nout.position = in.position;\n%@return out;\n}\n", copies];
    }

    if (noise) {
        [s appendString:@"static float random(float3 value) {\n"
                         "float r = dot(sin(value), float3(12.9898, 78.233, 37.719));\n"
                         "return fract(sin(r) * 143758.5453);\n}\n"];
    }

    [s appendString:bars ? @"fragment BarsPixel fragment_main(Varyings in [[stage_in]], constant Bars &bars [[buffer(2)]], texture2d<float> map [[texture(6)]]"
                         : @"fragment float4 fragment_main(Varyings in [[stage_in]]"];
    for (int i = 0; i < 2; i++) {
        if (cc->used_textures[i]) {
            [s appendFormat:@",\ntexture2d<float> texture%d [[texture(%d)]], sampler sampler%d [[sampler(%d)]]", i, i, i, i];
        }
    }
    if (noise) {
        [s appendString:@",\nconstant FrameUniforms &frame [[buffer(0)]]"];
    }
    if (material) {
        [s appendString:@",\nconstant Material &material [[buffer(1)]], sampler filter [[sampler(2)]],\n"
                         "texture2d<float> color0 [[texture(2)]], texture2d<float> relief0 [[texture(3)]],\n"
                         "texture2d<float> color1 [[texture(4)]], texture2d<float> relief1 [[texture(5)]]"];
    }
    if (player) {
        [s appendString:paint ? @",\nconstant Paint &paint [[buffer(1)]], texture2d<float> wear [[texture(2)]]" : treasure ? @",\nconstant Treasure &treasure [[buffer(1)]]" : @",\nconstant Body &body [[buffer(1)]]"];
    }
    if (water) {
        [s appendString:@",\nconstant Water &water [[buffer(1)]], texture2d<float> behind [[texture(2)]], depth2d<float> depth [[texture(3)]], texture2d<float> coarse [[texture(4)]]"];
    }
    [s appendString:@") {\n"];
    if (bars) {
        [s appendString:@"Bar bar = find_bar(map, sampler0, bars, in.surface, in.uv, in.camera, in.p0, in.p1, in.p2, in.plane, in.gu, in.gv, in.scale, in.thick);\n"
                         "uint covered = uint(bar.cover * bars.samples + 0.5);\n"
                         "if (covered == 0) discard_fragment();\n"
                         "float seen = bars.pixel * bar.along;\n"
                         "float3 dx = normalize(in.p1 - in.p0) * seen, dy = cross(in.plane, dx);\n"
                         "seen = max(seen, 0.7 * in.thick * smoothstep(0.75, 0.2, abs(dot(bar.normal, in.plane))));\n" // The image would become stripes on the sides
                         "dx = normalize(dx) * seen, dy = normalize(dy) * seen;\n"
                         "float2 uvdx = float2(dot(in.gu, dx), dot(in.gv, dx)), uvdy = float2(dot(in.gu, dy), dot(in.gv, dy));\n"];
    }
    for (int i = 0; i < 2; i++) {
        if (cc->used_textures[i]) {
            [s appendFormat:bars ? @"float4 tex%d = float4(texture%d.sample(sampler%d, bar.uv, gradient2d(uvdx, uvdy)).rgb, 1.0);\n" : @"float4 tex%d = texture%d.sample(sampler%d, in.uv);\n", i, i, i];
        }
    }
    if (bars) {
        [s appendString:@"Surface made = surface_at(filter, material, tex0, bar.uv, uvdx, uvdy, bar.at, dx, dy, true, bar.side, bar.normal, bar.side, float4(0.0), float4(0.0), in.camera, in.sun, color0, relief0, color1, relief1);\n"
                         "tex0.rgb = made.color;\n"];
    } else if (material) {
        [s appendString:@"float3 rounded = rounded_normal(in.smooth, normalize(in.normal), in.edges, in.neighbor0, in.neighbor1, in.neighbor2, in.neighbor3, material.parts[0].round > 0.0 ? material.parts[0].round : material.parts[0].mapping == 2 ? 34.0 : 13.0);\n"
                         "Surface made = surface_at(filter, material, tex0, in.uv, dfdx(in.uv), dfdy(in.uv), in.surface, dfdx(in.surface), dfdy(in.surface), false, in.normal, rounded, normalize(in.lit > 0.5 ? in.smooth : in.normal), in.edges, in.seams, in.camera, in.sun, color0, relief0, color1, relief1);\n"
                         "tex0.rgb = made.color;\n"];
    }
    [s appendFormat:@"float4 texel = float4(%@, %@);\n", formula_expr(cc, 0), cc->opt_alpha ? formula_expr(cc, 1) : @"1.0"];

    if (water) {
        [s appendFormat:@"texel = water_color(texture0, sampler0, in.uv, %@, in.position.xy, in.surface, in.normal, in.camera, in.sun, behind, depth, coarse, water);\n",
                        cc->num_inputs > 0 ? @"in.input1.rgb" : @"float3(1.0)"];
    }
    if (cc->opt_texture_edge && cc->opt_alpha) {
        [s appendString:@"if (texel.a > 0.3) texel.a = 1.0; else discard_fragment();\n"];
    }
    if (material) {
        [s appendString:@"texel.rgb = saturate(texel.rgb) + made.shine * (1.0 - saturate(texel.rgb));\n"];
    }
    if (player) {
        [s appendString:paint ? @"texel.rgb = painted(saturate(texel.rgb), in.surface, in.smooth, in.neighbor0, paint, wear);\n" : treasure ? @"texel.rgb = polished(texel.rgb, in.surface, in.smooth, treasure);\n" : @"texel.rgb = weathered(texel.rgb, in.surface, in.smooth, in.neighbor0, body);\n"];
    }
    if (cc->opt_fog) {
        [s appendString:@"texel.rgb = mix(texel.rgb, in.fog.rgb, in.fog.a);\n"];
    }
    if (noise) {
        [s appendString:@"float2 cell = floor(in.position.xy * (240.0 / float(frame.window_height)));\n"
                         "texel.a *= floor(random(float3(cell, float(frame.frame_count))) + 0.5);\n"];
    }
    if (bars) {
        [s appendString:@"BarsPixel out;\nout.color = texel;\nout.mask = (1u << covered) - 1u;\n"
                         "float z = in.away * bar.along / max(length(in.surface - in.camera), 0.001);\n"
                         "out.depth = clamp(bars.far * (z - bars.near) / (bars.far - bars.near) / z - bars.bias, in.position.z, 1.0);\n"
                         "return out;\n}\n"];
    } else {
        [s appendString:@"return texel;\n}\n"];
    }
    return s;
}

static MTLRenderPipelineDescriptor *pipeline_descriptor(uint32_t shader_id, enum SurfaceKind kind);

static id<MTLRenderPipelineState> shader_pipeline(struct ShaderProgram *prg, int sample_shift, enum SurfaceKind kind) {
    int caster = state.caster != 0;
    if (prg->pipelines[caster][kind][sample_shift] == nil) {
        if (prg->descs[kind] == nil) {
            prg->descs[kind] = pipeline_descriptor(prg->shader_id, kind);
        }
        NSError *error = nil;
        prg->descs[kind].rasterSampleCount = 1 << sample_shift;
        // The pixels of casters have no alpha, so that their shadows and the footprints stay off them
        MTLRenderPipelineDescriptor *desc = [prg->descs[kind] copy];
        if (caster) {
            MTLRenderPipelineColorAttachmentDescriptor *color = desc.colorAttachments[0];
            if (!color.blendingEnabled) {
                color.sourceRGBBlendFactor = MTLBlendFactorOne;
                color.destinationRGBBlendFactor = MTLBlendFactorZero;
            }
            color.blendingEnabled = YES;
            color.sourceAlphaBlendFactor = color.destinationAlphaBlendFactor = MTLBlendFactorZero;
        }
        prg->pipelines[caster][kind][sample_shift] = [mtl.device newRenderPipelineStateWithDescriptor:desc error:&error];
        if (prg->pipelines[caster][kind][sample_shift] == nil) {
            fatal("pipeline creation failed", error);
        }
    }
    return prg->pipelines[caster][kind][sample_shift];
}

static MTLRenderPipelineDescriptor *pipeline_descriptor(uint32_t shader_id, enum SurfaceKind kind) {
    @autoreleasepool {
        struct CCFeatures cc;
        gfx_cc_get_features(shader_id, &cc);

        NSError *error = nil;
        NSString *source = shader_source(&cc, kind);
        id<MTLLibrary> library = [mtl.device newLibraryWithSource:source options:nil error:&error];
        if (library == nil) {
            fprintf(stderr, "%s\n", source.UTF8String);
            fatal("shader compilation failed", error);
        }

        // The layout of buf_vbo in gfx_pc.c
        MTLVertexDescriptor *layout = [MTLVertexDescriptor vertexDescriptor];
        __block NSUInteger num_floats = 0;
        __block NSUInteger attr = 0;
        void (^add_attribute)(NSUInteger) = ^(NSUInteger size) {
            static const MTLVertexFormat formats[] = { 0, 0, MTLVertexFormatFloat2, MTLVertexFormatFloat3, MTLVertexFormatFloat4 };
            layout.attributes[attr].format = formats[size];
            layout.attributes[attr].offset = num_floats * sizeof(float);
            layout.attributes[attr].bufferIndex = 0;
            num_floats += size;
            attr++;
        };
        add_attribute(4);
        if (cc.used_textures[0] || cc.used_textures[1]) {
            add_attribute(2);
        }
        if (cc.opt_fog) {
            add_attribute(4);
        }
        for (int i = 0; i < cc.num_inputs; i++) {
            add_attribute(cc.opt_alpha ? 4 : 3);
        }
        for (int i = 0; i < 9; i++) {
            add_attribute(3); // Only used by materials
        }
        add_attribute(4);
        add_attribute(4);
        layout.layouts[0].stride = num_floats * sizeof(float);

        MTLRenderPipelineDescriptor *desc = [MTLRenderPipelineDescriptor new];
        desc.label = [NSString stringWithFormat:@"cc %08x", shader_id];
        desc.vertexFunction = [library newFunctionWithName:@"vertex_main"];
        desc.fragmentFunction = [library newFunctionWithName:@"fragment_main"];
        desc.vertexDescriptor = kind == KIND_BARS ? nil : layout; // Reads whole triangles
        desc.depthAttachmentPixelFormat = DEPTH_FORMAT;
        MTLRenderPipelineColorAttachmentDescriptor *color = desc.colorAttachments[0];
        color.pixelFormat = COLOR_FORMAT;
        // gfx_pc always sets use_alpha to the same value as the shader's alpha option
        color.blendingEnabled = cc.opt_alpha && kind != KIND_WATER; // Water already has the ground in its color
        color.sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
        color.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
        color.sourceAlphaBlendFactor = MTLBlendFactorOne;
        color.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
        return desc;
    }
}

static struct ShaderProgram *gfx_metal_create_and_load_new_shader(uint32_t shader_id) {
    @autoreleasepool {
        struct CCFeatures cc;
        gfx_cc_get_features(shader_id, &cc);
        if (shader_program_pool_size == MAX_SHADERS) {
            fatal("too many shaders", nil);
        }

        struct ShaderProgram *prg = &shader_program_pool[shader_program_pool_size++];
        prg->shader_id = shader_id;
        prg->num_inputs = cc.num_inputs;
        prg->used_textures[0] = cc.used_textures[0];
        prg->used_textures[1] = cc.used_textures[1];
        prg->has_alpha = cc.opt_alpha;
        prg->used_noise = cc.opt_alpha && cc.opt_noise;
        prg->descs[0] = pipeline_descriptor(shader_id, KIND_PLAIN);
        gfx_metal_load_shader(prg);
        return prg;
    }
}

static struct ShaderProgram *gfx_metal_lookup_shader(uint32_t shader_id) {
    for (size_t i = 0; i < shader_program_pool_size; i++) {
        if (shader_program_pool[i].shader_id == shader_id) {
            return &shader_program_pool[i];
        }
    }
    return NULL;
}

static void gfx_metal_shader_get_info(struct ShaderProgram *prg, uint8_t *num_inputs, bool used_textures[2]) {
    *num_inputs = prg->num_inputs;
    used_textures[0] = prg->used_textures[0];
    used_textures[1] = prg->used_textures[1];
}

/* Textures */

static uint32_t gfx_metal_new_texture(void) {
    [textures addObject:[GfxMetalTexture new]];
    return (uint32_t) (textures.count - 1);
}

static void gfx_metal_select_texture(int tile, uint32_t texture_id) {
    state.active_tile = tile;
    state.texture_ids[tile] = texture_id;
}

static void gfx_metal_upload_texture(const uint8_t *rgba32_buf, int width, int height) {
    if (width <= 0 || height <= 0) {
        return;
    }
    @autoreleasepool {
        // Texture ids are reused when the cache in gfx_pc is full. Frames in flight might still read the
        // old contents, so always make a new texture. Uploads are cached, so this is not done every frame.
        MTLTextureDescriptor *desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                                                        width:width
                                                                                       height:height
                                                                                    mipmapped:NO];
        desc.storageMode = MTLStorageModeShared;
        desc.usage = MTLTextureUsageShaderRead;
        id<MTLTexture> texture = [mtl.device newTextureWithDescriptor:desc];
        [texture replaceRegion:MTLRegionMake2D(0, 0, width, height) mipmapLevel:0 withBytes:rgba32_buf bytesPerRow:4 * width];
        GfxMetalTexture *t = textures[state.texture_ids[state.active_tile]];
        t.texture = texture;
        t.hd = NO;
        t.material = nil;
        t.water = 0;
        t.lawn = 0;
        t.ground = GROUND_UNKNOWN;
        t.railing = NO;
        t.bars = NO;
        t.bars_map = nil;
        t.tree_shadow = NO;
        t.overgrown = nil;
        if (width * height <= 64 * 64) {
            unsigned int sum[3] = { 0, 0, 0 };
            for (int i = 0; i < 4 * width * height; i++) {
                if (i % 4 < 3) {
                    sum[i % 4] += rgba32_buf[i];
                }
            }
            for (int i = 0; i < 3; i++) {
                t->average[i] = sum[i] / (255.0f * width * height);
            }
        }
        t.generation++;
    }
}

static void gfx_metal_set_texture_source(int tile, const uint8_t *data, size_t size) {
    @autoreleasepool {
        GfxMetalTexture *t = textures[state.texture_ids[tile]];
        NSUInteger generation = t.generation;
        t.water = hd_textures_water(data, size);
        t.lawn = hd_textures_lawn(data, size);
        t.ground = ground_of_texture(data, size);
        t.railing = hd_textures_railing(data, size);
        t.bars = hd_textures_bars(data, size);
        t.tree_shadow = hd_textures_tree_shadow(data, size);
        t.material = hd_textures_material(data, size, false);
        t.overgrown = hd_textures_material(data, size, true);
        if (t.material != nil && t.material->mode < 3) {
            return;
        }
        hd_textures_find(data, size, ^(id<MTLTexture> replacement) {
            // The slot might be used for something else by the time this is loaded
            if (t.generation == generation) {
                t.texture = replacement;
                t.hd = YES;
                t.bars_map = nil;
            }
        });
    }
}

static bool gfx_metal_texture_reload_needed(void) {
    static char current[TEXTURE_PACK_NAME_SIZE];
    bool changed = strcmp(current, configTexturePack) != 0;
    strlcpy(current, configTexturePack, sizeof(current));
    return changed;
}

static int address_mode_index(uint32_t val) {
    return (val & TX_CLAMP) ? 2 : (val & TX_MIRROR) ? 1 : 0;
}

static void gfx_metal_set_sampler_parameters(int tile, bool linear_filter, uint32_t cms, uint32_t cmt) {
    GfxMetalTexture *t = textures[state.texture_ids[tile]];
    int s = address_mode_index(cms), v = address_mode_index(cmt);
    t.wrapS = s;
    t.wrapT = v;
    t.linear = linear_filter;
}

static id<MTLSamplerState> texture_sampler(GfxMetalTexture *t) {
    int scene = mtl.in_scene && gSceneEffects.valid;
    return t.hd ? mtl.hd_samplers[scene][t.wrapS][t.wrapT] : mtl.samplers[scene][t.linear][t.wrapS][t.wrapT];
}

static void make_samplers(unsigned int filter) {
    static const MTLSamplerAddressMode address_modes[] = {
        MTLSamplerAddressModeRepeat, MTLSamplerAddressModeMirrorRepeat, MTLSamplerAddressModeClampToEdge
    };
    static const int anisotropies[] = { 1, 1, 4, 8, 16 };
    for (int scene = 0; scene < 2; scene++) {
        unsigned int chosen = scene && filter < 5 ? filter : 3;
        for (int linear = 0; linear < 2; linear++) {
            for (int s = 0; s < 3; s++) {
                for (int t = 0; t < 3; t++) {
                    MTLSamplerDescriptor *desc = [MTLSamplerDescriptor new];
                    desc.minFilter = desc.magFilter = linear && chosen > 0 ? MTLSamplerMinMagFilterLinear : MTLSamplerMinMagFilterNearest;
                    desc.sAddressMode = address_modes[s];
                    desc.tAddressMode = address_modes[t];
                    mtl.samplers[scene][linear][s][t] = [mtl.device newSamplerStateWithDescriptor:desc];
                    if (linear) {
                        desc.minFilter = MTLSamplerMinMagFilterLinear; // Large images would glitter far away
                        desc.mipFilter = MTLSamplerMipFilterLinear;
                        desc.maxAnisotropy = anisotropies[chosen];
                        mtl.hd_samplers[scene][s][t] = [mtl.device newSamplerStateWithDescriptor:desc];
                    }
                }
            }
        }
    }
    mtl.surface_sampler = mtl.hd_samplers[1][0][0];
}

/* Draw state. Everything is applied lazily in draw_triangles. */

static void gfx_metal_set_depth_test(bool depth_test) {
    state.depth_test = depth_test;
}

static void gfx_metal_set_depth_mask(bool z_upd) {
    state.depth_mask = z_upd;
}

static void gfx_metal_set_zmode_decal(bool zmode_decal) {
    state.zmode_decal = zmode_decal;
}

static void gfx_metal_set_viewport(int x, int y, int width, int height) {
    state.viewport[0] = x;
    state.viewport[1] = y;
    state.viewport[2] = width;
    state.viewport[3] = height;
    applied.viewport_valid = false;
    applied.uniforms_valid = false;
}

static void gfx_metal_set_scissor(int x, int y, int width, int height) {
    state.scissor[0] = x;
    state.scissor[1] = y;
    state.scissor[2] = width;
    state.scissor[3] = height;
    applied.scissor_valid = false;
}

static void gfx_metal_set_use_alpha(bool use_alpha) {
    (void) use_alpha; // Part of the pipeline
}

static int clamp_int(int v, int lo, int hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

static void copy_behind_water(void);

// What water mirrors where there is nothing else
static void mirrored_sky(float sky[3]) {
    const struct SceneEffects *scene = &gSceneEffects;
    for (int i = 0; i < 3; i++) {
        sky[i] = scene->haze_color[i];
    }
    if (scene->open_sky) {
        // Bluer than the haze, unless it rains
        const float blue[3] = { 0.42f, 0.66f, 0.95f };
        float brightness = scene->haze_color[1];
        for (int i = 0; i < 3; i++) {
            sky[i] += (blue[i] * brightness * 1.1f - sky[i]) * 0.55f * (1.0f - scene->wetness);
        }
    }
    for (int i = 0; i < 3; i++) {
        sky[i] *= 1.0f - 0.38f * scene->clouds * (scene->snow > 0.0f ? 0.4f : 1.0f); // Mirrors the clouds
        if (scene->day.active) {
            float own = 0.55f * scene->haze_color[i] + 0.45f * scene->day.top[i];
            sky[i] += (own / fmaxf(scene->day.light[i], 0.1f) - sky[i]) * scene->day.own_haze;
            sky[i] = fminf(sky[i], 1.0f);
        }
    }
}

static void set_water_uniforms(void) {
    const struct SceneEffects *scene = &gSceneEffects;
    struct WaterUniforms u = { scene->near, scene->far, scene->tan_half_fov, (float) mtl.scene_color.width / mtl.scene_color.height };
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            u.axes[i][j] = j == 2 ? -scene->axes[i][j] : scene->axes[i][j];
        }
    }
    mirrored_sky(u.sky);
    memcpy(u.light, scene->day.light, sizeof(scene->day.light));
    u.time = state.time;
    u.wetness = scene->open_sky ? scene->wetness : 0.0f;
    u.open_sky = scene->open_sky;
    u.wind = scene->open_sky ? scene->wind : 0.0f;
    [mtl.encoder setFragmentBytes:&u length:sizeof(u) atIndex:1];
    [mtl.encoder setFragmentTexture:mtl.behind_color atIndex:2];
    [mtl.encoder setFragmentTexture:mtl.behind_depth atIndex:3];
    [mtl.encoder setFragmentTexture:mtl.behind_coarse atIndex:4];
}

static void apply_state(bool overgrown) {
    struct ShaderProgram *prg = state.shader;
    int water = prg->used_textures[0] && configWater && mtl.in_scene && gSceneEffects.valid ? textures[state.texture_ids[0]].water : 0;
    if (water != 0) {
        mtl.water_wanted = true;
        mtl.water = water;
        if (!mtl.can_continue || mtl.behind_color == nil) {
            water = 0; // From the next frame on
        } else if (!mtl.behind_copied) {
            copy_behind_water();
        }
    }
    id<MTLRenderCommandEncoder> enc = mtl.encoder;
    HdMaterial *material = prg->used_textures[0] && mtl.in_scene && gSceneEffects.valid ? textures[state.texture_ids[0]].material : nil;
    if (material != nil && overgrown && textures[state.texture_ids[0]].overgrown.ready) {
        material = textures[state.texture_ids[0]].overgrown;
    }
    if (material != nil && !material.ready) {
        material = nil; // Still loading
    }
    enum SurfaceKind kind = water != 0 ? KIND_WATER : material != nil ? KIND_MATERIAL : KIND_PLAIN;
    if (state.player >= BODY_PART_STAR && state.player <= BODY_PART_RED_COIN && !mtl.in_scene && gSceneEffects.valid) {
        kind = KIND_TREASURE;
    } else if (state.player && mtl.in_scene && gSceneEffects.valid) {
        // What is sent with his vertices isn't what the other kinds expect
        kind = state.player == BODY_PART_PAINTED_METAL ? (hd_textures_photo("metal").ready ? KIND_PAINTED : KIND_PLAIN)
               : state.player >= BODY_PART_STAR ? KIND_TREASURE
               : gSceneEffects.player_wet[0] + gSceneEffects.player_wet[1] + gSceneEffects.player_snow + gSceneEffects.player_mud[0] + gSceneEffects.player_mud[1] > 0.0f ? KIND_PLAYER : KIND_PLAIN;
    }
    if (kind != KIND_MATERIAL) {
        material = nil;
    }
    id<MTLRenderPipelineState> pipeline = shader_pipeline(prg, mtl.pass_sample_shift, kind);
    id<MTLTexture> target = mtl.in_scene ? mtl.scene_color : mtl.drawable.texture;
    int target_width = (int) target.width, target_height = (int) target.height;
    // The game counts in pixels of the window
    const double scale_x = target_width / (double) mtl.drawable.texture.width, scale_y = target_height / (double) mtl.drawable.texture.height;

    if (applied.pipeline != pipeline) {
        [enc setRenderPipelineState:pipeline];
        applied.pipeline = pipeline;
    }

    // Like in OpenGL, nothing is written to the depth buffer when the test is disabled
    id<MTLDepthStencilState> depth_state = mtl.depth_states[state.depth_test][state.depth_test && state.depth_mask];
    if (applied.depth_state != depth_state) {
        [enc setDepthStencilState:depth_state];
        applied.depth_state = depth_state;
    }

    if (applied.decal != state.zmode_decal) {
        float bias = state.zmode_decal ? -2.0f : 0.0f;
        [enc setDepthBias:bias slopeScale:bias clamp:0.0f];
        applied.decal = state.zmode_decal;
    }

    // gfx_pc counts y from the bottom, Metal from the top
    if (!applied.viewport_valid) {
        const int *v = state.viewport;
        [enc setViewport:(MTLViewport) { v[0] * scale_x, target_height - (v[1] + v[3]) * scale_y, v[2] * scale_x, v[3] * scale_y, 0.0, 1.0 }];
        applied.viewport_valid = true;
    }

    if (!applied.scissor_valid) {
        // Metal doesn't accept rectangles that reach outside the render target
        const int s[4] = { floor(state.scissor[0] * scale_x), floor(state.scissor[1] * scale_y), ceil(state.scissor[2] * scale_x), ceil(state.scissor[3] * scale_y) };
        int x0 = clamp_int(s[0], 0, target_width), x1 = clamp_int(s[0] + s[2], 0, target_width);
        int y0 = clamp_int(target_height - s[1] - s[3], 0, target_height), y1 = clamp_int(target_height - s[1], 0, target_height);
        applied.scissor_empty = x1 <= x0 || y1 <= y0;
        if (!applied.scissor_empty) {
            [enc setScissorRect:(MTLScissorRect) { x0, y0, x1 - x0, y1 - y0 }];
        }
        applied.scissor_valid = true;
    }

    for (int i = 0; i < 2; i++) {
        if (prg->used_textures[i]) {
            GfxMetalTexture *t = textures[state.texture_ids[i]];
            if (applied.textures[i] != t.texture) {
                [enc setFragmentTexture:t.texture atIndex:i];
                applied.textures[i] = t.texture;
            }
            id<MTLSamplerState> sampler = texture_sampler(t);
            if (applied.samplers[i] != sampler) {
                [enc setFragmentSamplerState:sampler atIndex:i];
                applied.samplers[i] = sampler;
            }
        }
    }

    int wrap[2] = { 0, 0 };
    if (material != nil && material->mode >= 3) {
        wrap[0] = textures[state.texture_ids[0]].wrapS;
        wrap[1] = textures[state.texture_ids[0]].wrapT;
    }
    // Objects stay dry, because they move: 0. Otherwise 2 if it can turn to mud, like the hills where grass grows on them.
    int ground = 0;
    if (material != nil && material->mode != 4 && state.caster == 0) {
        enum GroundKind kind = textures[state.texture_ids[0]].ground;
        bool soil = kind == GROUND_GRASS || kind == GROUND_EARTH || (kind == GROUND_UNKNOWN && material == textures[state.texture_ids[0]].overgrown);
        ground = soil ? 2 : 1;
    }
    if (material != nil && (applied.material != material || applied.ground != ground || memcmp(applied.wrap, wrap, sizeof(wrap)) != 0)) {
        static const float strengths[] = { 0.0f, 1.0f, 1.4f };
        struct MaterialUniforms u = { .mode = material->mode, .wetness = gSceneEffects.wetness, .time = fmodf(state.time, 3600.0f) };
        u.relief = strengths[configRelief <= 2 ? configRelief : 1];
        memcpy(u.repeat, material->repeat, sizeof(u.repeat));
        memcpy(u.wrap, wrap, sizeof(u.wrap));
        memcpy(applied.wrap, wrap, sizeof(wrap));
        applied.ground = ground;
        if (ground != 0 && gSceneEffects.open_sky) {
            u.puddles = gSceneEffects.puddles;
            u.mud = ground == 2 ? gSceneEffects.mud : 0.0f;
            u.soil = ground == 2;
            u.chosen = gSceneEffects.chosen_pools;
            mirrored_sky(u.sky);
            memcpy(u.eye, gSceneEffects.camera, sizeof(u.eye));
            memcpy(u.light_from, gSceneEffects.day.light_from, sizeof(u.light_from));
        }
        for (int i = 0; i < 2; i++) {
            const struct HdMaterialPart *part = &material->parts[i];
            int source = material->mode == 2 ? i : 0;
            u.parts[i] = (struct MaterialPart) { { part->tint[0], part->tint[1], part->tint[2] }, part->size, part->depth, part->mapping, part->round, part->gloss };
            [enc setFragmentTexture:material->colors[source] atIndex:2 + 2 * i];
            [enc setFragmentTexture:material->reliefs[source] atIndex:3 + 2 * i];
        }
        HdMaterial *wear = material->metal > 0.0f ? hd_textures_photo("metal") : nil;
        if (wear != nil && wear.ready) {
            u.metal = material->metal, u.rust = material->rust, u.cool = material->cool;
            [enc setFragmentTexture:wear->colors[0] atIndex:4];
            [enc setFragmentTexture:wear->reliefs[0] atIndex:5];
        }
        [enc setFragmentBytes:&u length:sizeof(u) atIndex:1];
        [enc setFragmentSamplerState:mtl.surface_sampler atIndex:2];
        applied.material = material;
    }

    if (kind == KIND_WATER && !applied.water_valid) {
        set_water_uniforms();
        applied.water_valid = true;
        applied.material = nil; // Uses the same places
        applied.player_valid = false;
    } else if (kind == KIND_MATERIAL) {
        applied.water_valid = applied.player_valid = false;
    } else if (kind == KIND_PLAYER && !applied.player_valid) {
        struct BodyUniforms u = { .snow = gSceneEffects.player_snow, .feet = gSceneEffects.player[1] - 75.0f, .water = gSceneEffects.player_water };
        memcpy(u.camera, gSceneEffects.camera, sizeof(gSceneEffects.camera));
        u.camera[3] = fmodf(state.time, 600.0f);
        memcpy(u.light_from, gSceneEffects.day.light_from, sizeof(gSceneEffects.day.light_from));
        memcpy(u.wet, gSceneEffects.player_wet, sizeof(u.wet));
        const float *mud = gSceneEffects.player_mud;
        float reaches = state.player == BODY_PART_FOOT ? 0.80f : state.player == BODY_PART_SHIN ? 0.66f : state.player == BODY_PART_THIGH ? 0.45f : 0.0f;
        u.mud = fmaxf(mud[0] * reaches, mud[1] * 0.60f);
        [enc setFragmentBytes:&u length:sizeof(u) atIndex:1];
        applied.player_valid = true;
        applied.material = nil;
        applied.water_valid = false;
    }

    if (kind == KIND_TREASURE && !applied.player_valid) {
        static const float colors[][2][3] = {
            { { 1.00f, 0.60f, 0.01f }, { 1.00f, 0.87f, 0.04f } }, // Star
            { { 1.00f, 0.60f, 0.02f }, { 1.00f, 0.88f, 0.08f } }, // Yellow coin
            { { 0.05f, 0.24f, 1.00f }, { 0.28f, 0.70f, 1.00f } }, // Blue coin
            { { 0.86f, 0.01f, 0.03f }, { 1.00f, 0.13f, 0.11f } }, // Red coin
        };
        struct TreasureUniforms u;
        memset(&u, 0, sizeof(u));
        memcpy(u.camera, gSceneEffects.camera, sizeof(gSceneEffects.camera));
        u.camera[3] = fmodf(state.time, 600.0f);
        memcpy(u.light_from, gSceneEffects.day.light_from, sizeof(gSceneEffects.day.light_from));
        memcpy(u.deep, colors[state.player - BODY_PART_STAR][0], sizeof(colors[0][0]));
        memcpy(u.bright, colors[state.player - BODY_PART_STAR][1], sizeof(colors[0][1]));
        u.deep[3] = state.player == BODY_PART_STAR ? 0.7f : 0.30f;
        u.bright[3] = gSceneEffects.day.night;
        if (!mtl.in_scene) {
            // On the HUD it is always day, and everything is seen from straight ahead
            const float light[3] = { -0.35f, 0.62f, 0.70f };
            for (int i = 0; i < 3; i++) {
                u.camera[i] += 1e5f * gSceneEffects.axes[2][i];
                u.light_from[i] = light[0] * gSceneEffects.axes[0][i] + light[1] * gSceneEffects.axes[1][i] + light[2] * gSceneEffects.axes[2][i];
            }
            u.bright[3] = 0.0f;
        }
        [enc setFragmentBytes:&u length:sizeof(u) atIndex:1];
        applied.player_valid = true;
        applied.material = nil;
        applied.water_valid = false;
    }

    if (kind == KIND_PAINTED && !applied.player_valid) {
        struct PaintUniforms u;
        memset(&u, 0, sizeof(u));
        memcpy(u.camera, gSceneEffects.camera, sizeof(gSceneEffects.camera));
        memcpy(u.light_from, gSceneEffects.day.light_from, sizeof(gSceneEffects.day.light_from));
        [enc setFragmentBytes:&u length:sizeof(u) atIndex:1];
        [enc setFragmentTexture:hd_textures_photo("metal")->colors[0] atIndex:2];
        applied.player_valid = true;
        applied.material = nil;
        applied.water_valid = false;
    }

    if (prg->used_noise && !applied.uniforms_valid) {
        struct FrameUniforms uniforms = { state.frame_count, state.viewport[3] > 0 ? MAX((int) (state.viewport[3] * scale_y), 1) : 1 };
        [enc setFragmentBytes:&uniforms length:sizeof(uniforms) atIndex:0];
        applied.uniforms_valid = true;
    }
}

// Returns where to write in this frame's memory for vertices
static void *allocate_vertices(size_t size, id<MTLBuffer> __strong *buffer, size_t *offset) {
    NSMutableArray<id<MTLBuffer>> *chunks = mtl.vertex_chunks[mtl.frame_index];
    mtl.chunk_pos = (mtl.chunk_pos + 15) & ~(size_t) 15; // For structs with float4
    if (mtl.chunk_pos + size > VERTEX_CHUNK_SIZE) {
        mtl.chunk_index++;
        mtl.chunk_pos = 0;
    }
    if (mtl.chunk_index == chunks.count) {
        [chunks addObject:[mtl.device newBufferWithLength:VERTEX_CHUNK_SIZE
                                                  options:MTLResourceStorageModeShared | MTLResourceCPUCacheModeWriteCombined]];
    }
    *buffer = chunks[mtl.chunk_index];
    *offset = mtl.chunk_pos;
    mtl.chunk_pos += size;
    return (uint8_t *) (*buffer).contents + *offset;
}

/* Grass */

#define MAX_POUNDS 4
_Static_assert(MAX_FLAT_TRACKS == 10, "also in grass_source");
// Must match struct Grass in grass_source
struct GrassUniforms {
    float near, far, tan_half_fov, aspect;
    float axes[3][4];
    float camera[4];
    float color[4]; // Of the ground
    float fog[4];
    float time, wind, wetness, pixel; // Size of a pixel at distance 1
    float spacing, full, range, photo;
    float origin[4]; // Of the object: x and z, then the cosine and sine of its turn
    float sun[4];
    float mud, chosen, blown, unused; // Chosen: the pools are those of the castle
    float flowers[4]; // How far they are open, how much they hang, and whether they grow in the grass
    float pounds[MAX_POUNDS][4]; // Where the player fell on it: the place and how flat it still is
    struct FlatTrack tracks[MAX_FLAT_TRACKS]; // And where he slid
    int num_tracks, unused2[3];
};

#define BLADES_PER_TUFT 3
#define VERTICES_PER_BLADE 5
#define TUFTS_PER_DRAW 8192
#define FLOWER_INDICES (12 + 45 + 12)

static NSString *const grass_source = @R"MSL(
struct Grass {
    float near, far, tan_half_fov, aspect;
    float4 axes[3]; // Of the world, with z away from the camera
    float4 camera, color, fog;
    float time, wind, wetness, pixel;
    float spacing, full, range, photo;
    float4 origin, sun;
    float mud, chosen, blown;
    float4 flowers;
    float4 pounds[4];
    float4 tracks[20];
    int num_tracks;
};
struct Tuft {
    packed_float3 position;
    ushort rank, random;
    uchar4 shade;
    char4 lean;
};
struct GrassVaryings {
    float4 position [[position]];
    float3 color;
};
constexpr sampler ground_sampler(filter::linear, mip_filter::linear, address::repeat);

static float number(float seed) {
    return fract(sin(seed * 12.9898) * 43758.5453);
}

// What each blade looks like must turn with the object it grows on
static float2 turned(float2 v, constant Grass &g) {
    return float2(g.origin.z * v.x + g.origin.w * v.y, g.origin.z * v.y - g.origin.w * v.x);
}
static float3 before_turn(float3 p, constant Grass &g) {
    float2 v = p.xz - g.origin.xy;
    v = float2(g.origin.z * v.x - g.origin.w * v.y, g.origin.w * v.x + g.origin.z * v.y) + g.origin.xy;
    return float3(v.x, p.y, v.y);
}

// On a slope the wind doesn't push blades into the ground
static float3 along_ground(float2 v, float3 up) {
    float3 flat = float3(v.x, 0.0, v.y);
    return flat - up * dot(flat, up);
}

// Pressed flat and outwards where he fell. The last one is how much.
static float3 pounded(float3 p, constant Grass &g) {
    float3 all = 0.0;
    for (int i = 0; i < 4; i++) {
        float3 d = p - g.pounds[i].xyz;
        float away = length(d.xz), k = g.pounds[i].w * smoothstep(74.0, 44.0, away) * smoothstep(60.0, 30.0, abs(d.y));
        all = k > all.z ? float3(d.xz / max(away, 1.0) * k, k) : all;
    }
    for (int i = 0; i < g.num_tracks; i++) {
        // Flat in the direction that he slid
        float4 from = g.tracks[2 * i], to = g.tracks[2 * i + 1];
        float3 way = to.xyz - from.xyz, d = p - from.xyz;
        float t = saturate(dot(d, way) / max(dot(way, way), 1.0));
        d -= way * t;
        float k = to.w * smoothstep(from.w, from.w - 10.0, length(d.xz)) * smoothstep(60.0, 30.0, abs(d.y));
        all = k > all.z ? float3(way.xz / max(length(way), 1.0) * k, k) : all;
    }
    return all;
}

vertex GrassVaryings grass_vertex(uint vertex_id [[vertex_id]], uint instance [[instance_id]], const device Tuft *tufts [[buffer(0)]],
                                  constant Grass &g [[buffer(1)]], texture2d<float> ground [[texture(0)]]) {
    Tuft t = tufts[instance];
    uint blade = vertex_id / 5, k = vertex_id % 5;
    float along = k < 2 ? 0.0 : k < 4 ? 0.55 : 1.0, side = k == 4 ? 0.0 : k % 2 == 0 ? -1.0 : 1.0;
    float seed = float(t.random) / 65536.0 * 7.0 + float(blade) * 1.37 + 0.31;
    float r0 = number(seed), r1 = number(seed + 3.1), r2 = number(seed + 5.7), r3 = number(seed + 8.3);

    float3 p = float3(t.position);
    float distance = length(p - g.camera.xyz);
    // The same as density() in grass.c
    float kept = (distance <= g.full ? 1.0 : pow(g.full / distance, 1.4)) * saturate((g.range - distance) / (0.3 * g.range));
    // Those that disappear next have already become short
    float grown = saturate((kept - float(t.rank) / 65535.0) / (0.25 * kept + 0.0001));

    float2 lean = float2(t.lean.xy) / 127.0, push = float2(t.lean.zw) / 127.0;
    float3 up = float3(lean.x, sqrt(max(1.0 - dot(lean, lean), 0.0)), lean.y);
    float3 pound = pounded(p, g);
    push = mix(push, pound.xy * 0.95, pound.z);
    float3 place = before_turn(p, g);
    if (g.mud > 0.0) {
        grown *= 1.0 - 0.97 * mud_at(hollows(place.xz, g.chosen != 0.0), up.y, g.mud, 0.0);
    }
    float patch = noise(place / 260.0 + 3.0);
    float height = (9.0 + 9.0 * r0) * (0.7 + 0.6 * patch) * grown * (1.0 - 0.45 * pound.z);

    float angle = r1 * 6.2832;
    float2 facing = turned(float2(cos(angle), sin(angle)), g), aside = turned((float2(r2, r3) - 0.5) * g.spacing * 1.3, g);
    p.xz += aside;
    p.y -= dot(aside, lean) / max(up.y, 0.3);

    // Gusts travel over the lawn, and each blade trembles a little
    const float2 wind_direction = normalize(float2(1.0, 0.35));
    float gust = noise(float3(p.xz / 420.0 - wind_direction * (0.5 * g.time + 1.1 * g.blown), g.time * 0.12));
    float tremble = sin(3.0 * g.time + 5.0 * g.blown + r2 * 6.2832 + dot(p.xz, wind_direction) * 0.03);
    float2 bend = facing * (0.18 + 0.35 * r3);
    bend += wind_direction * g.wind * (1.7 * smoothstep(0.25, 0.8, gust) + 0.18 * tremble);
    bend *= 1.0 - 0.7 * saturate(length(push));
    bend += push * 2.6;
    float bent = length(bend);
    // Bent blades keep their length
    float3 tip = (up + along_ground(bend, up) * along) / sqrt(1.0 + bent * bent * along);
    tip *= 1.0 - 0.45 * saturate(length(push));
    float3 at = p + tip * height * along;

    float3 to_camera = normalize(g.camera.xyz - p);
    float width = (0.75 + 0.55 * r2) / sqrt(max(kept, 0.02)) * (g.spacing / 9.0);
    width = max(width, 0.55 * g.pixel * distance) * (1.0 - 0.45 * along) * min(1.0, grown * 2.0);
    // Turned partly to the camera, so that no blade is seen from its edge
    float3 across = normalize(cross(to_camera, up) + 0.6 * float3(facing.x, 0.0, facing.y));
    at += across * side * width;

    float3 rel = at - g.camera.xyz;
    float3 v = g.axes[0].xyz * rel.x + g.axes[1].xyz * rel.y + g.axes[2].xyz * rel.z;

    GrassVaryings out;
    out.position = float4(v.x / (g.tan_half_fov * g.aspect), v.y / g.tan_half_fov, g.far * (v.z - g.near) / (g.far - g.near), v.z);

    // The color of the ground, so that both look like one lawn from a distance
    float3 color = g.color.rgb;
    if (g.photo > 0.0) {
        color *= ground.sample(ground_sampler, float2(0.5), level(20.0)).rgb;
    }
    color *= 0.9 + 0.13 * noise(place / 1100.0) + 0.07 * noise(place / 310.0 + 7.0);
    float near = saturate(1.3 - distance / g.range * 1.5);
    float light = mix(1.0, mix(0.5, 1.28, along) * (0.86 + 0.28 * r3), near);
    color *= light;
    // Some blades are yellower, and the sun shines through them
    const float3 sun = g.sun.xyz;
    float through = pow(saturate(dot(-to_camera, sun)), 2.0) * along * (1.0 - g.wetness);
    color *= mix(float3(1.0), float3(1.28, 1.05, 0.8), near * along * (0.7 * r1 * r1 + 0.5 * through));
    color *= 1.0 + 0.25 * near * along * g.wind * smoothstep(0.45, 0.85, gust);
    color *= 1.1 * (1.0 - 0.16 * g.wetness);
    color = saturate(color * float3(t.shade.rgb) / 255.0);
    out.color = mix(color, g.fog.rgb, float(t.shade.a) / 255.0);
    return out;
}

fragment float4 grass_fragment(GrassVaryings in [[stage_in]]) {
    return float4(in.color, 1.0);
}

// A stem with two leaves (10 vertices) and a flower with five petals around its heart (22)
vertex GrassVaryings flower_vertex(uint k [[vertex_id]], uint instance [[instance_id]], const device Tuft *tufts [[buffer(0)]],
                                   constant Grass &g [[buffer(1)]]) {
    Tuft t = tufts[instance];
    float seed = float(t.random) / 65536.0 * 7.0 + 0.77;
    float r0 = number(seed), r1 = number(seed + 3.1), r2 = number(seed + 5.7), r3 = number(seed + 8.3);
    float3 p = float3(t.position);
    float distance = length(p - g.camera.xyz);
    float kept = (distance <= g.full ? 1.0 : pow(g.full / distance, 1.4)) * saturate((g.range - distance) / (0.3 * g.range));
    float grown = saturate((kept - float(t.rank) / 65535.0) / (0.25 * kept + 0.0001));
    float2 lean = float2(t.lean.xy) / 127.0, push = float2(t.lean.zw) / 127.0;
    float3 up = float3(lean.x, sqrt(max(1.0 - dot(lean, lean), 0.0)), lean.y);

    float3 pound = pounded(p, g);
    push = mix(push, pound.xy * 0.95, pound.z);
    if (g.mud > 0.0) {
        grown *= 1.0 - 0.97 * mud_at(hollows(before_turn(p, g).xz, g.chosen != 0.0), up.y, g.mud, 0.0);
    }

    // Mostly small yellow ones, with larger pink and white ones between them, like in the original image
    bool large = r0 > 0.84;
    float3 petals = !large ? mix(float3(1.0, 0.72, 0.05), float3(1.0, 0.9, 0.16), r2) : r0 > 0.955 ? float3(1.0, 0.93, 0.97) : mix(float3(0.98, 0.36, 0.55), float3(1.0, 0.6, 0.78), r2);
    float3 heart = large ? float3(1.0, 0.82, 0.2) : float3(0.93, 0.5, 0.04);
    if (g.flowers.z > 0.0) {
        // Each part of a meadow has more of one color
        float3 place = float3(t.position);
        float which = noise(float3(place.x / 340.0, 5.0, place.z / 340.0)) + 0.34 * (r0 - 0.5);
        large = r2 > 0.62;
        petals = which < 0.40 ? mix(float3(1.0, 0.95, 0.93), float3(1.0, 0.84, 0.90), r3) : which < 0.52 ? mix(float3(0.98, 0.34, 0.54), float3(1.0, 0.56, 0.74), r3)
                 : which < 0.62 ? mix(float3(1.0, 0.74, 0.04), float3(1.0, 0.90, 0.16), r3) : mix(float3(0.56, 0.36, 0.95), float3(0.72, 0.52, 1.0), r3);
        heart = which >= 0.52 && which < 0.62 ? float3(0.93, 0.5, 0.04) : float3(1.0, 0.80, 0.14);
    }
    float size = (large ? 10.0 + 3.0 * r1 : 6.2 + 2.2 * r1) * grown * min(1.0 / sqrt(max(kept, 0.02)), 2.2);
    float height = (large ? 22.0 + 9.0 * r3 : 16.0 + 9.0 * r3) * grown * (1.0 - 0.55 * saturate(length(push)));
    height *= 1.0 + 0.15 * g.flowers.z;
    // Not all at the same time
    float closed = 1.0 - smoothstep(0.0, 1.0, saturate(g.flowers.x * 1.6 - 0.6 * r1)), hangs = smoothstep(0.0, 1.0, saturate(g.flowers.y * 1.5 - 0.5 * r0));

    const float2 wind_direction = normalize(float2(1.0, 0.35));
    float gust = noise(float3(p.xz / 420.0 - wind_direction * (0.5 * g.time + 1.1 * g.blown), g.time * 0.12));
    float angle = r1 * 6.2832;
    float2 bend = float2(cos(angle), sin(angle)) * 0.22;
    bend += wind_direction * g.wind * (0.8 * smoothstep(0.25, 0.8, gust) + 0.14 * sin(2.5 * g.time + 4.0 * g.blown + r2 * 6.2832));
    bend += push * 2.0 + float2(cos(angle), sin(angle)) * hangs * (0.25 + 0.35 * r2);
    float3 stem = normalize(up + along_ground(bend, up));
    float3 to_camera = normalize(g.camera.xyz - p), across = normalize(cross(to_camera, stem));
    float thick = max(0.45, 0.5 * g.pixel * distance);

    float3 at, color;
    if (k < 4) {
        at = p + stem * height * float(k / 2) + across * (k % 2 == 0 ? -thick : thick);
        color = float3(0.16, 0.42, 0.06) * (k < 2 ? 0.6 : 1.0);
    } else if (k < 10) {
        uint leaf = (k - 4) / 3, corner = (k - 4) % 3;
        float a = angle + (leaf == 0 ? 0.6 : 3.6);
        float3 out = float3(cos(a), 0.0, sin(a));
        float3 base = p + stem * height * 0.12;
        at = corner == 2 ? base + out * height * 0.55 + up * height * 0.42 : base + (corner == 0 ? -1.0 : 1.0) * float3(-out.z, 0.0, out.x) * height * 0.11;
        color = float3(0.2, 0.52, 0.07) * (corner == 2 ? 1.15 : 0.65);
    } else {
        // Open to the sky, and a little to one side
        float3 axis = normalize(stem * (1.0 - 1.25 * hangs) + (0.35 * (1.0 - closed) + 0.75 * hangs) * float3(cos(angle), 0.0, sin(angle)));
        float3 x = normalize(cross(axis, float3(0.0, 0.0, 1.0))), y = cross(x, axis);
        float3 middle = p + stem * height;
        if (k < 26) {
            // The hollow between two petals, then the two corners of the end of a petal, and so on around the middle
            uint i = k - 10, part = i == 15 ? 3 : i % 3;
            float a = angle + (float(i / 3) + (part == 1 ? 0.27 : part == 2 ? 0.73 : 0.0)) * 1.256637;
            // Closed, the petals stand up around the heart and show their backs
            float r = part == 3 ? 0.0 : part == 0 ? 0.40 * (1.0 - 0.3 * closed) : mix(0.97, 0.17, closed);
            float along = part == 3 ? 0.0 : part == 0 ? 0.42 * closed : mix(0.16, 1.10, closed);
            at = middle + (x * cos(a) + y * sin(a)) * size * r + axis * size * along;
            color = petals * (part == 3 ? 0.7 : part == 0 ? 0.78 : part == 1 ? 1.08 : 1.0);
            color = mix(color, part == 3 ? float3(0.20, 0.46, 0.08) : part == 0 ? mix(petals * 0.66, float3(0.24, 0.50, 0.10), 0.45) : petals * (part == 1 ? 0.90 : 0.82), closed);
        } else {
            uint i = k - 26;
            float a = float(i) * 1.04720;
            at = middle + (x * cos(a) + y * sin(a)) * size * 0.3 * (1.0 - 0.7 * closed) + axis * size * mix(0.13, 0.2, closed);
            color = heart * (i % 2 == 0 ? 0.92 : 1.08);
        }
    }

    float3 rel = at - g.camera.xyz;
    float3 v = g.axes[0].xyz * rel.x + g.axes[1].xyz * rel.y + g.axes[2].xyz * rel.z;
    GrassVaryings out;
    out.position = float4(v.x / (g.tan_half_fov * g.aspect), v.y / g.tan_half_fov, g.far * (v.z - g.near) / (g.far - g.near), v.z);
    color = saturate(color * (0.9 + 0.2 * r2) * (1.0 - 0.16 * g.wetness) * float3(t.shade.rgb) / 255.0);
    out.color = mix(color, g.fog.rgb, float(t.shade.a) / 255.0);
    return out;
}
)MSL";

static void init_grass(void) {
    NSError *error = nil;
    NSString *source = [NSString stringWithFormat:@"#include <metal_stdlib>\nusing namespace metal;\n%@%@", surface_source, grass_source];
    id<MTLLibrary> library = [mtl.device newLibraryWithSource:source options:nil error:&error];
    if (library == nil) {
        fatal("shader compilation failed", error);
    }
    for (int flowers = 0; flowers < 2; flowers++) {
        MTLRenderPipelineDescriptor *desc = mtl.grass_descs[flowers] = [MTLRenderPipelineDescriptor new];
        desc.label = flowers ? @"flowers" : @"grass";
        desc.vertexFunction = [library newFunctionWithName:flowers ? @"flower_vertex" : @"grass_vertex"];
        desc.fragmentFunction = [library newFunctionWithName:@"grass_fragment"];
        desc.colorAttachments[0].pixelFormat = COLOR_FORMAT;
        desc.depthAttachmentPixelFormat = DEPTH_FORMAT;
    }

    static const uint16_t blade[9] = { 0, 1, 2, 2, 1, 3, 2, 3, 4 };
    uint16_t indices[9 * BLADES_PER_TUFT];
    for (int i = 0; i < 9 * BLADES_PER_TUFT; i++) {
        indices[i] = blade[i % 9] + i / 9 * VERTICES_PER_BLADE;
    }
    mtl.grass_indices = [mtl.device newBufferWithBytes:indices length:sizeof(indices) options:MTLResourceStorageModeShared];

    uint16_t flower[FLOWER_INDICES] = { 0, 1, 2, 2, 1, 3, 4, 5, 6, 7, 8, 9 };
    int n = 12;
    for (int i = 0; i < 15; i++) {
        flower[n++] = 25, flower[n++] = 10 + i, flower[n++] = 10 + (i + 1) % 15;
    }
    for (int i = 1; i < 5; i++) {
        flower[n++] = 26, flower[n++] = 26 + i, flower[n++] = 27 + i;
    }
    mtl.flower_indices = [mtl.device newBufferWithBytes:flower length:sizeof(flower) options:MTLResourceStorageModeShared];
}

// The cosine and sine of how far an object is turned around the y axis, from how it sees the sun.
// Without atan2f: the game has a function of that name, which takes x and y the other way around.
static void turn_of(const float sun[3], const float world_sun[3], float turn[2]) {
    float c = world_sun[0] * sun[0] + world_sun[2] * sun[2], s = world_sun[0] * sun[2] - world_sun[2] * sun[0];
    float length = sqrtf(c * c + s * s);
    if (length == 0.0f || (c > 0.0f && fabsf(s) < 0.002f * length)) {
        turn[0] = 1.0f, turn[1] = 0.0f;
    } else {
        turn[0] = c / length, turn[1] = s / length;
    }
}

// Lets grass grow on the triangles that were just drawn
static void draw_grass(const float *vertices, size_t num_floats, size_t num_triangles, bool flowers, bool meadow) {
    const struct SceneEffects *scene = &gSceneEffects;
    struct CCFeatures cc;
    gfx_cc_get_features(state.shader->shader_id, &cc);
    const size_t fog = 6, inputs = cc.opt_fog ? 10 : 6, surface = num_floats - SURFACE_FLOATS;
    const float spacing = (configGrass == 1 ? 8.5f : 6.5f) * (meadow ? 2.2f : flowers ? 1.1f : 1.0f);
    const float aspect = (float) mtl.scene_color.width / mtl.scene_color.height;

    grass_begin(aspect, spacing);

    const bool sides = textures[state.texture_ids[0]].lawn == 3;
    bool started = false;
    struct GrassUniforms u;
    for (size_t i = 0; i < num_triangles; i++) {
        const float *v = vertices + 3 * i * num_floats;
        float corners[3][3], shades[3][4];
        // Where it is and how it is turned follows from how it sees the camera and the sun
        const float *camera = v + surface + 9, *sun = v + surface + 12;
        const float *world_sun = scene->day.light_from;
        if (fabsf(sun[1] - world_sun[1]) > 0.02f) {
            continue; // Tilted
        }
        float turn[2];
        turn_of(sun, world_sun, turn);
        const float c = turn[0], s = turn[1];
        const float origin[3] = { scene->camera[0] - (c * camera[0] + s * camera[2]), scene->camera[1] - camera[1],
                                  scene->camera[2] - (c * camera[2] - s * camera[0]) };
        for (int j = 0; j < 3; j++, v += num_floats) {
            const float *p = v + surface;
            corners[j][0] = origin[0] + c * p[0] + s * p[2];
            corners[j][1] = origin[1] + p[1];
            corners[j][2] = origin[2] + c * p[2] - s * p[0];
            for (int k = 0; k < 3; k++) {
                shades[j][k] = cc.num_inputs > 0 ? v[inputs + k] : 1.0f;
            }
            shades[j][3] = cc.opt_fog ? v[fog + 3] : 0.0f;
        }
        size_t count;
        const struct GrassTuft *tufts = sides ? grass_on_side(origin, corners, shades, &count)
                                                : grass_on_triangle(origin, turn, corners, shades, &count);
        if (meadow) {
            count = grass_keep_meadows(count);
        }
        if (count == 0) {
            continue;
        }

        id<MTLRenderCommandEncoder> enc = mtl.encoder;
        if (!started) {
            started = true;
            int shift = mtl.pass_sample_shift;
            if (mtl.grass_pipelines[flowers][shift] == nil) {
                NSError *error = nil;
                mtl.grass_descs[flowers].rasterSampleCount = 1 << shift;
                mtl.grass_pipelines[flowers][shift] = [mtl.device newRenderPipelineStateWithDescriptor:mtl.grass_descs[flowers] error:&error];
                if (mtl.grass_pipelines[flowers][shift] == nil) {
                    fatal("pipeline creation failed", error);
                }
            }
            GfxMetalTexture *t = textures[state.texture_ids[0]];
            HdMaterial *material = t.overgrown != nil ? t.overgrown : t.material;
            if (material != nil && (!material.ready || material->mode >= 3)) {
                material = nil;
            }
            u = (struct GrassUniforms) { scene->near, scene->far, scene->tan_half_fov, aspect };
            for (int a = 0; a < 3; a++) {
                for (int b = 0; b < 3; b++) {
                    u.axes[a][b] = b == 2 ? -scene->axes[a][b] : scene->axes[a][b];
                }
                u.camera[a] = scene->camera[a];
                u.color[a] = material != nil ? material->parts[0].tint[a] : t->average[a];
                u.fog[a] = cc.opt_fog ? vertices[fog + a] : 0.0f;
            }
            u.photo = material != nil;
            if (textures[state.texture_ids[0]].lawn >= 2) {
                // Leaves between the flowers
                const float green[3] = { 0.22f, 0.52f, 0.08f };
                const float leaves[3] = { 0.20f, 0.66f, 0.07f };
                memcpy(u.color, sides ? leaves : green, sizeof(green));
                u.photo = 0.0f;
            }
            u.time = state.time;
            u.blown = state.blown;
            memcpy(u.sun, scene->day.light_from, sizeof(scene->day.light_from));
            u.wind = scene->wind;
            u.wetness = scene->open_sky ? scene->wetness : 0.0f;
            u.mud = scene->open_sky && state.caster == 0 ? scene->mud : 0.0f;
            u.chosen = scene->chosen_pools;
            u.flowers[0] = scene->flowers, u.flowers[1] = scene->droop, u.flowers[2] = meadow;
            for (int i = scene->num_prints - 1, n = 0; i >= 0; i--) {
                const struct ScenePrint *print = &scene->prints[i];
                if (print->kind >= PRINT_ROUND && print->kind < PRINT_SLIDE) {
                    // The strongest are the newest
                    int weakest = n < MAX_POUNDS ? n++ : 0;
                    for (int j = 0; n == MAX_POUNDS && j < MAX_POUNDS; j++) {
                        weakest = u.pounds[j][3] < u.pounds[weakest][3] ? j : weakest;
                    }
                    if (print->strength > u.pounds[weakest][3]) {
                        memcpy(u.pounds[weakest], print->position, sizeof(print->position));
                        u.pounds[weakest][3] = print->strength;
                    }
                }
            }
            u.num_tracks = scene->num_flat_tracks;
            memcpy(u.tracks, scene->flat_tracks, sizeof(u.tracks));
            u.pixel = 2.0f * scene->tan_half_fov / mtl.scene_color.height;
            u.spacing = spacing;
            u.full = GRASS_FULL;
            u.range = GRASS_RANGE;
            [enc setRenderPipelineState:mtl.grass_pipelines[flowers][shift]];
            [enc setDepthStencilState:mtl.depth_states[1][1]];
            [enc setDepthBias:0.0f slopeScale:0.0f clamp:0.0f];
            [enc setVertexTexture:material != nil ? material->colors[0] : t.texture atIndex:0];
            applied.pipeline = nil;
            applied.depth_state = nil;
            applied.decal = false;
            applied.vertex_buffer = nil;
        }
        const float place[4] = { origin[0], origin[2], c, s };
        memcpy(u.origin, place, sizeof(place));
        [enc setVertexBytes:&u length:sizeof(u) atIndex:1];
        while (count > 0) {
            size_t n = count < TUFTS_PER_DRAW ? count : TUFTS_PER_DRAW, offset;
            id<MTLBuffer> buffer;
            memcpy(allocate_vertices(n * sizeof(*tufts), &buffer, &offset), tufts, n * sizeof(*tufts));
            [enc setVertexBuffer:buffer offset:offset atIndex:0];
            [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:flowers ? FLOWER_INDICES : 9 * BLADES_PER_TUFT
                             indexType:MTLIndexTypeUInt16 indexBuffer:flowers ? mtl.flower_indices : mtl.grass_indices
                     indexBufferOffset:0 instanceCount:n];
            tufts += n;
            count -= n;
        }
    }
}

/* Railings. The original is a flat image of posts under a handrail. */

#define POST_RINGS 19
#define BEAM_RINGS 6
#define RAILING_SIDES 16
#define MAX_RAILING_PARTS 2048

enum RailingShape { SHAPE_POST, SHAPE_HANDRAIL, SHAPE_CURB };

// Must match struct RailingPart in railing_source
struct RailingPart {
    float from[3], height; // Of the whole railing
    float to[3];           // The other end, or the direction of the railing for posts
    uint32_t shape;
    float shade[4];
};
struct RailingUniforms {
    float near, far, tan_half_fov, aspect;
    float axes[3][4], camera[4];
    float tints[2][4]; // Gloss in the last one
    float sun[4];
};

static NSString *const railing_source = @R"MSL(
struct RailingPart {
    packed_float3 from;
    float height;
    packed_float3 to;
    uint shape;
    float4 shade;
};
struct Railing {
    float near, far, tan_half_fov, aspect;
    float4 axes[3]; // Of the world, with z away from the camera
    float4 camera;
    float4 tints[2];
    float4 sun;
};
struct RailingVaryings {
    float4 position [[position]];
    float3 world, normal;
    float2 uv;
    float4 shade;
    float dark;
    uint shape [[flat]];
};

// Height and radius of a turned post, from the foot to the handrail
constant float2 post_profile[19] = {
    { 0.000, 11.0 }, { 0.055, 11.0 }, { 0.075, 9.6 }, { 0.105, 9.8 }, { 0.130, 8.0 }, { 0.160, 4.9 }, { 0.215, 5.0 }, { 0.300, 7.0 }, { 0.400, 9.4 }, { 0.500, 11.0 },
    { 0.590, 11.2 }, { 0.670, 9.7 }, { 0.740, 7.0 }, { 0.790, 5.0 }, { 0.820, 5.0 }, { 0.840, 7.4 }, { 0.880, 7.4 }, { 0.905, 9.8 }, { 1.000, 9.8 },
};

vertex RailingVaryings railing_vertex(uint k [[vertex_id]], uint instance [[instance_id]], const device RailingPart *parts [[buffer(0)]],
                                      constant Railing &g [[buffer(1)]]) {
    RailingPart part = parts[instance];
    uint ring = k / 17, side = k % 17;
    float angle = float(side) * 6.283185 / 16.0, scale = part.height / 102.0;
    float2 round = float2(cos(angle), sin(angle));
    float3 from = float3(part.from), to = float3(part.to);
    RailingVaryings out;
    out.dark = 1.0;

    if (part.shape == 0) {
        float2 at = post_profile[ring], before = post_profile[max(int(ring) - 1, 0)], after = post_profile[min(ring + 1, 18u)];
        float full = 90.0 * scale;
        float3 across = float3(-to.z, 0.0, to.x), out_dir = to * round.x + across * round.y;
        out.world = from + out_dir * at.y * scale + float3(0.0, at.x * full, 0.0);
        float2 along = float2((after.x - before.x) * 90.0, after.y - before.y);
        out.normal = normalize(out_dir * along.x - float3(0.0, along.y, 0.0));
        out.dark = 0.62 + 0.38 * smoothstep(3.0, 9.0, at.y);
        out.uv = float2(dot(out.world, to) + dot(out.world, across), out.world.y) / 170.0 + fract(dot(from, float3(0.137, 0.0, 0.219)));
    } else {
        bool curb = part.shape == 2;
        float3 dir = normalize(to - from), across = normalize(cross(float3(0.0, 1.0, 0.0), dir)), up = cross(dir, across);
        float2 half_size = (curb ? float2(11.5, 3.2) : float2(12.5, 7.6)) * scale;
        float2 bent = sign(round) * pow(abs(round), curb ? 0.35 : 0.62);
        bool cap = ring == 0 || ring == 5;
        float3 end = ring < 3 ? from - dir * 4.0 * scale : to + dir * 4.0 * scale;
        float3 middle = end + up * (curb ? 2.0 : 94.4) * scale;
        out.world = middle + (cap ? 0.0 : 1.0) * (across * bent.x * half_size.x + up * bent.y * half_size.y);
        out.normal = ring < 2 ? -dir : ring > 3 ? dir : normalize(across * bent.x / half_size.x + up * bent.y / half_size.y);
        out.uv = float2(float(side) / 16.0 * 0.42, dot(out.world, dir) / 330.0);
        if (curb) {
            out.uv = float2(dot(out.world, dir), dot(out.world, across) + out.world.y) / 170.0;
        }
    }
    out.shape = part.shape;
    out.shade = part.shade;
    float3 rel = out.world - g.camera.xyz;
    float3 v = g.axes[0].xyz * rel.x + g.axes[1].xyz * rel.y + g.axes[2].xyz * rel.z;
    out.position = float4(v.x / (g.tan_half_fov * g.aspect), v.y / g.tan_half_fov, g.far * (v.z - g.near) / (g.far - g.near), v.z);
    return out;
}

fragment float4 railing_fragment(RailingVaryings in [[stage_in]], constant Railing &g [[buffer(1)]],
                                 texture2d<float> wood [[texture(0)]], texture2d<float> stone [[texture(1)]]) {
    float4 tint = g.tints[in.shape == 1 ? 0 : 1];
    float3 color = (in.shape == 1 ? wood.sample(surface_sampler, in.uv) : stone.sample(surface_sampler, in.uv)).rgb * tint.rgb;
    const float3 sun = g.sun.xyz;
    float3 n = normalize(in.normal), view = normalize(g.camera.xyz - in.world);
    float light = 0.5 + 0.5 * dot(n, sun);
    if (in.shape != 1) {
        color *= 1.3; // The average of the original includes the shadows painted on it
    }
    color *= (0.42 + 0.78 * light * light + 0.10 * saturate(-dot(n, sun))) * in.dark;
    float shine = 0.6 * pow(saturate(dot(n, normalize(view + sun))), 45.0) + 0.25 * pow(1.0 - saturate(dot(n, view)), 4.0);
    color = saturate(color) * in.shade.rgb;
    color += tint.a * shine * (1.0 - color);
    return float4(color, 1.0);
}
)MSL";

static void init_railings(void) {
    NSError *error = nil;
    NSString *source = [NSString stringWithFormat:@"#include <metal_stdlib>\nusing namespace metal;\n%@%@", surface_source, railing_source];
    id<MTLLibrary> library = [mtl.device newLibraryWithSource:source options:nil error:&error];
    if (library == nil) {
        fatal("shader compilation failed", error);
    }
    mtl.railing_desc = [MTLRenderPipelineDescriptor new];
    mtl.railing_desc.label = @"railing";
    mtl.railing_desc.vertexFunction = [library newFunctionWithName:@"railing_vertex"];
    mtl.railing_desc.fragmentFunction = [library newFunctionWithName:@"railing_fragment"];
    mtl.railing_desc.colorAttachments[0].pixelFormat = COLOR_FORMAT;
    mtl.railing_desc.depthAttachmentPixelFormat = DEPTH_FORMAT;

    // The beams use the first rings
    uint16_t indices[(POST_RINGS - 1) * RAILING_SIDES * 6];
    int n = 0;
    for (int ring = 0; ring < POST_RINGS - 1; ring++) {
        for (int side = 0; side < RAILING_SIDES; side++) {
            uint16_t a = ring * (RAILING_SIDES + 1) + side, b = a + RAILING_SIDES + 1;
            const uint16_t quad[6] = { a, a + 1, b, b, a + 1, b + 1 };
            memcpy(&indices[n], quad, sizeof(quad));
            n += 6;
        }
    }
    mtl.railing_indices = [mtl.device newBufferWithBytes:indices length:sizeof(indices) options:MTLResourceStorageModeShared];
}

// Returns false when the original image must be drawn
static bool draw_railings(const float *vertices, size_t num_floats, size_t num_triangles) {
    static struct RailingPart posts[MAX_RAILING_PARTS], beams[MAX_RAILING_PARTS];
    const struct SceneEffects *scene = &gSceneEffects;
    HdMaterial *material = textures[state.texture_ids[0]].overgrown;
    if (material == nil || !material.ready || material->mode != 2 || configRelief == 0) {
        return false;
    }
    struct CCFeatures cc;
    gfx_cc_get_features(state.shader->shader_id, &cc);
    const size_t inputs = cc.opt_fog ? 10 : 6, surface = num_floats - SURFACE_FLOATS;
    int num_posts = 0, num_beams = 0;

    for (size_t i = 0; i < num_triangles; i++) {
        const float *v = vertices + 3 * i * num_floats;
        const float *sun = v + surface + 12, *camera = v + surface + 9;
        const float *world_sun = scene->day.light_from;
        if (fabsf(sun[1] - world_sun[1]) > 0.02f) {
            return false; // Tilted
        }
        float turn[2];
        turn_of(sun, world_sun, turn);
        const float c = turn[0], s = turn[1];
        float p[3][3], u[3], w[3], lo_u = INFINITY, hi_u = -INFINITY, lo_w = INFINITY, hi_w = -INFINITY;
        for (int j = 0; j < 3; j++) {
            const float *q = v + j * num_floats + surface;
            p[j][0] = scene->camera[0] + c * (q[0] - camera[0]) + s * (q[2] - camera[2]);
            p[j][1] = scene->camera[1] + q[1] - camera[1];
            p[j][2] = scene->camera[2] + c * (q[2] - camera[2]) - s * (q[0] - camera[0]);
            u[j] = v[j * num_floats + 4], w[j] = v[j * num_floats + 5];
            lo_u = fminf(lo_u, u[j]), hi_u = fmaxf(hi_u, u[j]);
            lo_w = fminf(lo_w, w[j]), hi_w = fmaxf(hi_w, w[j]);
        }
        // Where any place on the image is, from the three corners
        float det = (u[1] - u[0]) * (w[2] - w[0]) - (u[2] - u[0]) * (w[1] - w[0]);
        if (fabsf(det) < 1e-4f) {
            continue;
        }
        float per_u[3], per_w[3], from[3], to[3], height = 0.0f, length = 0.0f;
        for (int k = 0; k < 3; k++) {
            float a = p[1][k] - p[0][k], b = p[2][k] - p[0][k];
            per_u[k] = (a * (w[2] - w[0]) - b * (w[1] - w[0])) / det;
            per_w[k] = (b * (u[1] - u[0]) - a * (u[2] - u[0])) / det;
            from[k] = p[0][k] + per_u[k] * (lo_u - u[0]) + per_w[k] * (hi_w - w[0]);
            to[k] = from[k] + per_u[k] * (hi_u - lo_u);
            length += (to[k] - from[k]) * (to[k] - from[k]);
        }
        height = -per_w[1] * (hi_w - lo_w);
        length = sqrtf(length);
        if (height < 20.0f || height > 400.0f || length < 1.0f) {
            continue;
        }
        // Both triangles of a rectangle give the same part
        bool known = false;
        for (int j = 0; j < num_beams && !known; j += 2) {
            float d = 0.0f;
            for (int k = 0; k < 3; k++) {
                d += fabsf(beams[j].from[k] - from[k]) + fabsf(beams[j].to[k] - to[k]);
            }
            known = d < 4.0f;
        }
        if (known) {
            continue;
        }
        struct RailingPart part = { .height = height, .shape = SHAPE_HANDRAIL, .shade = { 1, 1, 1, 1 } };
        memcpy(part.from, from, sizeof(from));
        memcpy(part.to, to, sizeof(to));
        for (int k = 0; k < 3 && cc.num_inputs > 0; k++) {
            part.shade[k] = v[inputs + k];
        }
        if (num_beams + 2 > MAX_RAILING_PARTS) {
            break;
        }
        beams[num_beams++] = part;
        part.shape = SHAPE_CURB;
        beams[num_beams++] = part;

        // Two posts for each repetition of the image
        float flat = hypotf(to[0] - from[0], to[2] - from[2]);
        if (flat < 1.0f) {
            continue;
        }
        part.shape = SHAPE_POST;
        part.to[0] = (to[0] - from[0]) / flat, part.to[1] = 0.0f, part.to[2] = (to[2] - from[2]) / flat;
        for (float k = ceilf((lo_u - 0.265f) * 2.0f - 0.001f); k * 0.5f + 0.265f < hi_u - 0.001f && num_posts < MAX_RAILING_PARTS; k++) {
            for (int a = 0; a < 3; a++) {
                part.from[a] = from[a] + per_u[a] * (k * 0.5f + 0.265f - lo_u);
            }
            posts[num_posts++] = part;
        }
    }
    if (num_beams == 0) {
        return true;
    }

    id<MTLRenderCommandEncoder> enc = mtl.encoder;
    int shift = mtl.pass_sample_shift;
    if (mtl.railing_pipelines[shift] == nil) {
        NSError *error = nil;
        mtl.railing_desc.rasterSampleCount = 1 << shift;
        mtl.railing_pipelines[shift] = [mtl.device newRenderPipelineStateWithDescriptor:mtl.railing_desc error:&error];
        if (mtl.railing_pipelines[shift] == nil) {
            fatal("pipeline creation failed", error);
        }
    }
    struct RailingUniforms g = { scene->near, scene->far, scene->tan_half_fov, (float) mtl.scene_color.width / mtl.scene_color.height };
    for (int a = 0; a < 3; a++) {
        for (int b = 0; b < 3; b++) {
            g.axes[a][b] = b == 2 ? -scene->axes[a][b] : scene->axes[a][b];
        }
        g.camera[a] = scene->camera[a];
    }
    for (int i = 0; i < 2; i++) {
        memcpy(g.tints[i], material->parts[i].tint, sizeof(material->parts[i].tint));
        g.tints[i][3] = material->parts[i].gloss;
    }
    memcpy(g.sun, scene->day.light_from, sizeof(scene->day.light_from));
    [enc setRenderPipelineState:mtl.railing_pipelines[shift]];
    [enc setDepthStencilState:mtl.depth_states[1][1]];
    [enc setDepthBias:0.0f slopeScale:0.0f clamp:0.0f];
    [enc setVertexBytes:&g length:sizeof(g) atIndex:1];
    [enc setFragmentBytes:&g length:sizeof(g) atIndex:1];
    [enc setFragmentTexture:material->colors[0] atIndex:0];
    [enc setFragmentTexture:material->colors[1] atIndex:1];
    for (int i = 0; i < 2; i++) {
        size_t count = i == 0 ? num_beams : num_posts, offset;
        if (count == 0) {
            continue;
        }
        id<MTLBuffer> buffer;
        memcpy(allocate_vertices(count * sizeof(struct RailingPart), &buffer, &offset), i == 0 ? beams : posts, count * sizeof(struct RailingPart));
        [enc setVertexBuffer:buffer offset:offset atIndex:0];
        [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:((i == 0 ? BEAM_RINGS : POST_RINGS) - 1) * RAILING_SIDES * 6
                         indexType:MTLIndexTypeUInt16 indexBuffer:mtl.railing_indices indexBufferOffset:0 instanceCount:count];
    }
    bool viewport_valid = applied.viewport_valid, scissor_valid = applied.scissor_valid, scissor_empty = applied.scissor_empty;
    memset(&applied, 0, sizeof(applied));
    applied.viewport_valid = viewport_valid, applied.scissor_valid = scissor_valid, applied.scissor_empty = scissor_empty;
    return true;
}

/* Trees */

// Must match struct Tree in tree_source
struct TreeUniforms {
    float near, far, tan_half_fov, aspect;
    float axes[3][4];
    float camera[4];   // state.blown in the last one
    float position[4]; // Scale in the last one
    float shadow[4];   // Like in struct EffectUniforms
    float turn, time, wind, wetness;
    float snow, dust, detail, samples;
    float opacity; // Of the shadow
    int32_t kind, photo;
    float clear;     // Radius around the line to the player without leaves
    float player[4];
    float sun[4], lean[4];
};

static NSString *const tree_source = @R"MSL(
struct TreeVertex {
    packed_float3 position, center, normal, face;
    packed_float2 uv;
    float open, flex, phase, part, rank, dry;
};
struct Tree {
    float near, far, tan_half_fov, aspect;
    float4 axes[3]; // Of the world, with z away from the camera
    float4 camera, position, shadow;
    float turn, time, wind, wetness;
    float snow, dust, detail, samples;
    float opacity;
    int kind, photo;
    float clear;
    float4 player;
    float4 sun, lean;
};
struct TreeVaryings {
    float4 position [[position]];
    float3 world, normal, face;
    float2 uv;
    float open, phase, height, dry;
    int part [[flat]];
};
struct TreeShadowVaryings {
    float4 position [[position]];
    float2 uv;
    float height;
    int part [[flat]];
};
constexpr sampler leaf_sampler(filter::linear, mip_filter::linear, address::clamp_to_edge, max_anisotropy(4));

static float3 turned(float3 v, float2 t) {
    return float3(v.x * t.y + v.z * t.x, v.y, v.z * t.y - v.x * t.x);
}

// Where the wind and the weather have moved a vertex to
static float3 tree_position(TreeVertex v, constant Tree &g) {
    float2 t = float2(sin(g.turn), cos(g.turn));
    float blown = g.camera.w;
    float3 center = turned(float3(v.center), t), p = turned(float3(v.position), t), root = g.position.xyz;
    if ((v.part > 0.5 && v.part < 2.5) || v.part > 4.5) {
        // Far away there are fewer but larger leaves
        float size = v.part > 4.5 ? 1.0 : saturate((g.detail - v.rank) / 0.12) * min(1.0 / sqrt(g.detail), 1.7);
        if (g.clear > 0.0) {
            // Those that would hide the player make way, bit by bit, or they would blink when the camera turns
            float3 line = g.player.xyz - g.camera.xyz, from = root + center * g.position.w - g.camera.xyz;
            float along = dot(from, line) / max(dot(line, line), 1.0);
            float away = length(from - line * clamp(along, 0.0, 1.0));
            size *= smoothstep(0.55, 2.0, away / g.clear + 1.5 * smoothstep(1.0, 1.0 + 60.0 / max(length(line), 1.0), along));
        }
        p = center + (p - center) * size;
    }
    const float3 wind = normalize(float3(1.0, 0.0, 0.35));
    float turn = v.phase * 6.2832;
    float gust = smoothstep(0.2, 0.85, noise(float3((root.xz + center.xz) / 520.0 - wind.xz * (0.35 * g.time + 0.9 * blown), g.time * 0.11)));
    float ripple = noise(float3((root + center) / 105.0 - wind * (0.7 * g.time + 1.7 * blown)));
    float h = max(p.y, 0.0) / 500.0;
    // The trunk hardly moves, as the player climbs it
    float3 moved = wind * h * h * g.wind * (5.0 * gust + 1.5 * sin(g.time * 1.3 + root.x));
    if (g.kind == 4) {
        // Palm leaves are blown to one side and beat
        float push = g.wind * (0.35 + 0.65 * gust);
        moved += v.flex * (wind * 88.0 * push + float3(0.0, -34.0 * push + (3.0 + 13.0 * g.wind) * sin(1.6 * g.time + 4.5 * blown + turn), 0.0));
        moved.y -= v.flex * 16.0 * g.wetness;
    } else {
        float stiff = g.kind == 1 ? 1.0 : 0.62;
        moved += v.flex * stiff * wind * g.wind * (24.0 * gust + 15.0 * (ripple - 0.4));
        moved.y += v.flex * stiff * ((1.0 + 7.0 * g.wind) * sin(1.1 * g.time + 2.0 * blown + turn + center.x * 0.02) - 7.0 * g.wetness - 7.0 * g.snow * float(g.kind == 1));
    }
    if (v.part > 0.5 && v.part < 1.5) {
        // Every twig trembles
        float shake = sin(2.2 * g.time + 8.0 * blown + turn * 3.0) * (0.05 + 0.30 * g.wind * ripple);
        moved += float3(v.face) * shake * dot(p - center, normalize(float3(0.6, 1.0, 0.5)));
    }
    return root + (p + moved) * g.position.w;
}

vertex TreeVaryings tree_vertex(uint k [[vertex_id]], const device TreeVertex *vertices [[buffer(0)]], constant Tree &g [[buffer(1)]]) {
    TreeVertex v = vertices[k];
    float2 t = float2(sin(g.turn), cos(g.turn));
    TreeVaryings out;
    out.world = tree_position(v, g);
    out.normal = turned(float3(v.normal), t);
    out.face = turned(float3(v.face), t);
    out.uv = float2(v.uv);
    out.open = v.open;
    out.phase = v.phase;
    out.height = v.position[1];
    out.dry = v.dry;
    out.part = int(v.part + 0.5);
    float3 rel = out.world - g.camera.xyz;
    float3 a = g.axes[0].xyz * rel.x + g.axes[1].xyz * rel.y + g.axes[2].xyz * rel.z;
    out.position = float4(a.x / (g.tan_half_fov * g.aspect), a.y / g.tan_half_fov, g.far * (a.z - g.near) / (g.far - g.near), a.z);
    return out;
}

struct TreePixel {
    float4 color [[color(0)]];
    uint mask [[sample_mask]];
};

fragment TreePixel tree_fragment(TreeVaryings in [[stage_in]], bool front [[front_facing]], constant Tree &g [[buffer(1)]],
                                 texture2d_array<float> leaves [[texture(0)]], texture2d<float> bark [[texture(1)]], texture2d<float> relief [[texture(2)]]) {
    const float3 sun = g.sun.xyz;
    float3 view = normalize(g.camera.xyz - in.world), n = normalize(in.normal), face = normalize(in.face);
    float dull = 1.0 - 0.45 * g.wetness - 0.2 * g.snow;
    TreePixel out;
    out.mask = 0xFFFFFFFF;
    float3 color;

    if (in.part == 0 || in.part == 4) {
        float hollow = 1.0;
        if (in.part == 4) {
            color = float3(0.33, 0.20, 0.09) * (0.75 + 0.5 * noise(in.world / 2.5));
        } else {
            color = float3(0.40, 0.27, 0.16) * (0.65 + 0.7 * noise(float3(in.uv.x * 26.0, in.uv.y * 5.0, 1.0)));
            if (g.photo != 0) {
                float4 r = relief.sample(surface_sampler, in.uv);
                float3 along = normalize(float3(0.0, 1.0, 0.0) - n * n.y + 0.001), across = cross(along, n);
                n = normalize(n - 0.9 * ((r.x * 2.0 - 1.0) * across + (r.y * 2.0 - 1.0) * along));
                hollow = mix(0.45, 1.1, smoothstep(0.2, 0.7, r.b));
                color = bark.sample(surface_sampler, in.uv).rgb * float3(1.30, 1.02, 0.80);
            }
            if (g.kind == 4) {
                // Rings where leaves used to be
                float ring = fract(in.height / 15.0 + 0.25 * noise(float3(in.uv.x * 9.0, in.height / 40.0, 0.0)));
                color = mix(color, float3(0.62, 0.50, 0.36) * (0.7 + 0.5 * dot(color, float3(0.6))), 0.6);
                hollow *= mix(0.5, 1.1, smoothstep(0.0, 0.25, ring)) * mix(1.0, 0.82, ring);
                n = normalize(n + float3(0.0, 0.5 * (0.5 - ring), 0.0));
            } else if (g.snow == 0.0) {
                // Moss at the foot
                float moss = smoothstep(0.52, 0.72, noise(in.world / 13.0)) * smoothstep(110.0, 10.0, in.height);
                color = mix(color, float3(0.20, 0.34, 0.08), 0.65 * moss);
            }
        }
        float light = 0.55 + 0.75 * saturate(0.25 + 0.75 * dot(n, sun)) * dull;
        color *= light * hollow * mix(0.55, 1.0, in.open) * (1.0 - 0.30 * g.wetness);
        color += g.wetness * 0.22 * pow(saturate(dot(n, normalize(view + sun))), 30.0);
        color += g.wetness * 0.08 * pow(1.0 - saturate(dot(n, view)), 3.0);
        // Snow blown against one side, and on top of the branches
        float snow = g.snow * max(smoothstep(0.25, 0.6, n.y + 0.35 * (noise(in.world / 7.0) - 0.5)),
                                  0.9 * smoothstep(0.62, 0.86, dot(n, normalize(float3(-1.0, 0.25, -0.35))) + 0.5 * (noise(in.world / 11.0) - 0.5)));
        color = mix(color, float3(0.86, 0.91, 0.98) * (0.55 + 0.45 * light), snow);
    } else {
        // A little blurred, as a sharp image twinkles when the camera moves
        float4 leaf = in.part == 5 ? float4(0.25 + 0.5 * noise(in.world / 6.0), 0.4, 0.6, 1.0) : leaves.sample(leaf_sampler, in.uv, in.part - 1, bias(mix(0.6, 1.2, smoothstep(900.0, 2200.0, length(g.camera.xyz - in.world)))));
        if (in.part < 3) {
            // Those that are seen from their edge would be thin lines that come and go
            float turned_to = abs(dot(normalize(cross(dfdx(in.world), dfdy(in.world))), view));
            leaf.a *= in.part == 1 ? smoothstep(0.04, 0.30, turned_to) : smoothstep(0.02, 0.16, turned_to);
        }
        float cover = saturate((leaf.a - 0.5) / max(fwidth(leaf.a), 0.0001) + 0.5);
        uint covered = uint(cover * g.samples + 0.5);
        if (covered == 0) {
            discard_fragment();
        }
        out.mask = (1u << covered) - 1u;

        face = dot(face, view) < 0.0 ? -face : face;
        float3 light_color, dark_color;
        if (in.part == 1 || in.part == 5) {
            dark_color = float3(0.09, 0.36, 0.03), light_color = float3(0.42, 0.90, 0.10);
        } else if (in.part == 2) {
            dark_color = float3(0.02, 0.14, 0.05), light_color = float3(0.25, 0.60, 0.20);
        } else {
            dark_color = float3(0.10, 0.31, 0.04), light_color = float3(0.46, 0.76, 0.16);
        }
        color = mix(dark_color, light_color, saturate(in.part == 2 ? (leaf.r - 0.5) * 1.6 + 0.3 * in.uv.y : leaf.r * 1.35 - 0.28));
        // No two twigs have quite the same green
        color *= mix(float3(0.84, 0.92, 0.80), float3(1.20, 1.06, 1.05), in.phase);
        if (leaf.b < 0.35 && in.part != 3) {
            color = float3(0.27, 0.18, 0.09); // Wood
        }
        color = mix(color, float3(0.60, 0.42, 0.17) * (0.4 + 0.8 * leaf.r), in.dry);

        float open = in.open * (in.part == 2 ? 0.38 + 0.62 * smoothstep(0.05, 0.75, in.uv.y) : 1.0);
        float toward = dot(normalize(n * 0.75 + face * 0.35), sun);
        float direct = smoothstep(-0.35, 0.95, toward) * smoothstep(0.15, 0.95, open) * dull;
        float3 light = mix(float3(0.50, 0.57, 0.50), float3(0.64, 0.68, 0.66), n.y * 0.5 + 0.5) * (0.42 + 0.68 * open) + float3(1.0, 0.93, 0.78) * 0.80 * direct;
        // The sun shines through the leaves
        float through = pow(saturate(dot(-view, sun)), 3.0) * leaf.b * open * dull;
        light += float3(0.75, 0.95, 0.25) * 0.8 * through;
        color *= light;
        // Wet leaves are darker but shine
        color *= 1.0 - 0.20 * g.wetness;
        float shine = pow(saturate(dot(normalize(face + 0.4 * n), normalize(view + sun))), mix(18.0, 40.0, g.wetness));
        color += float3(0.85, 0.95, 1.0) * shine * open * (in.part == 2 ? 0.05 : 0.10) * (1.0 + 2.6 * g.wetness);
        color = mix(color, float3(0.80, 0.62, 0.38) * (0.35 + 0.6 * dot(light, float3(0.4))), 0.28 * g.dust);

        // Snow stays on what lies flat, more on the tops, and hides the green only where the twigs are dense
        float above = smoothstep(0.05, 0.6, face.y) * 0.75 + 0.25 * smoothstep(-0.2, 0.7, n.y);
        float drift = 0.5 + 0.9 * noise(in.world / 26.0);
        float kept = in.part == 2 ? smoothstep(0.25, 0.75, leaf.g + 0.35 * (g.snow - 0.6)) : smoothstep(0.1, 0.8, leaf.g);
        float snow = saturate(g.snow * above * drift * kept * 1.25 * smoothstep(0.1, 0.6, open));
        color = mix(color, float3(0.90, 0.95, 1.02) * (0.52 + 0.40 * dot(light, float3(0.35))), snow);
    }
    out.color = float4(saturate(color), 0.0);
    return out;
}

// Seen from above, like shadow_vertex does it for characters
vertex TreeShadowVaryings tree_shadow_vertex(uint k [[vertex_id]], const device TreeVertex *vertices [[buffer(0)]], constant Tree &g [[buffer(1)]]) {
    TreeVertex v = vertices[k];
    float3 p = tree_position(v, g);
    TreeShadowVaryings out;
    float2 on_map = (p.xz - max(p.y - g.position.y, 0.0) * g.lean.xy - g.shadow.xz) / g.shadow.w;
    out.height = p.y - g.shadow.y;
    out.position = float4(on_map.x, -on_map.y, saturate(0.5 - out.height / 20000.0), 1.0);
    out.uv = float2(v.uv);
    out.part = int(v.part + 0.5);
    return out;
}
fragment float4 tree_shadow_fragment(TreeShadowVaryings in [[stage_in]], constant Tree &g [[buffer(1)]], texture2d_array<float> leaves [[texture(0)]]) {
    if (in.part > 0 && in.part < 4 && leaves.sample(leaf_sampler, in.uv, in.part - 1).a < 0.4) {
        discard_fragment();
    }
    return float4(in.height, g.position.y - g.shadow.y, -g.opacity, 1.0); // Negative: not one of the casters
}
)MSL";

static void init_trees(void) {
    NSError *error = nil;
    NSString *source = [NSString stringWithFormat:@"#include <metal_stdlib>\nusing namespace metal;\n%@%@", surface_source, tree_source];
    id<MTLLibrary> library = [mtl.device newLibraryWithSource:source options:nil error:&error];
    if (library == nil) {
        fatal("shader compilation failed", error);
    }
    mtl.tree_desc = [MTLRenderPipelineDescriptor new];
    mtl.tree_desc.label = @"trees";
    mtl.tree_desc.vertexFunction = [library newFunctionWithName:@"tree_vertex"];
    mtl.tree_desc.fragmentFunction = [library newFunctionWithName:@"tree_fragment"];
    mtl.tree_desc.colorAttachments[0].pixelFormat = COLOR_FORMAT;
    mtl.tree_desc.depthAttachmentPixelFormat = DEPTH_FORMAT;

    MTLRenderPipelineDescriptor *desc = [MTLRenderPipelineDescriptor new];
    desc.label = @"shadows of trees";
    desc.vertexFunction = [library newFunctionWithName:@"tree_shadow_vertex"];
    desc.fragmentFunction = [library newFunctionWithName:@"tree_shadow_fragment"];
    desc.colorAttachments[0].pixelFormat = mtl.shadow_map.pixelFormat;
    desc.depthAttachmentPixelFormat = mtl.shadow_depth.pixelFormat;
    mtl.tree_shadow_pipeline = [mtl.device newRenderPipelineStateWithDescriptor:desc error:&error];
    if (mtl.tree_shadow_pipeline == nil) {
        fatal("pipeline creation failed", error);
    }
    MTLTextureDescriptor *one = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:1 height:1 mipmapped:NO];
    mtl.white = [mtl.device newTextureWithDescriptor:one];
    [mtl.white replaceRegion:MTLRegionMake2D(0, 0, 1, 1) mipmapLevel:0 withBytes:(uint8_t[4]) { 255, 255, 255, 255 } bytesPerRow:4];
    gCanDrawTrees = true;
}

// Made when the first tree is seen
static void make_leaves(void) {
    MTLTextureDescriptor *desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:TREE_IMAGE_SIZE height:TREE_IMAGE_SIZE mipmapped:YES];
    desc.textureType = MTLTextureType2DArray;
    desc.arrayLength = TREE_IMAGES;
    mtl.leaves = [mtl.device newTextureWithDescriptor:desc];
    uint8_t *images = malloc(TREE_IMAGES * TREE_IMAGE_SIZE * TREE_IMAGE_SIZE * 4);
    for (int i = 0; i < TREE_IMAGES; i++) {
        tree_image(i, images + i * TREE_IMAGE_SIZE * TREE_IMAGE_SIZE * 4);
    }
    dispatch_apply(TREE_IMAGES, DISPATCH_APPLY_AUTO, ^(size_t image) {
        uint8_t *pixels = images + image * TREE_IMAGE_SIZE * TREE_IMAGE_SIZE * 4;
        float wanted = 0.0f;
        for (int level = 0, size = TREE_IMAGE_SIZE; size > 0; level++, size /= 2) {
            // Leaves must not get thinner when they are far away, so as much as before stays above one half
            int counts[256] = { 0 };
            for (int i = 0; i < size * size; i++) {
                counts[pixels[4 * i + 3]]++;
            }
            int limit = 255, sum = 0;
            if (level == 0) {
                for (int a = 128; a < 256; a++) {
                    wanted += counts[a];
                }
                wanted /= size * size;
                limit = 128;
            } else {
                while (limit > 1 && (sum += counts[limit]) < wanted * size * size) {
                    limit--;
                }
            }
            uint8_t *level_pixels = malloc(size * size * 4);
            memcpy(level_pixels, pixels, size * size * 4);
            for (int i = 0; i < size * size; i++) {
                level_pixels[4 * i + 3] = fminf(pixels[4 * i + 3] * 128.0f / limit, 255.0f);
            }
            [mtl.leaves replaceRegion:MTLRegionMake2D(0, 0, size, size) mipmapLevel:level slice:image withBytes:level_pixels bytesPerRow:size * 4 bytesPerImage:0];
            free(level_pixels);
            for (int y = 0; y < size / 2; y++) {
                for (int x = 0; x < size / 2; x++) {
                    const uint8_t *first = &pixels[4 * (2 * y * size + 2 * x)];
                    const uint8_t *q[4] = { first, first + 4, first + 4 * size, first + 4 * size + 4 };
                    int alpha = q[0][3] + q[1][3] + q[2][3] + q[3][3], sums[3] = { 0 };
                    for (int j = 0; j < 4; j++) {
                        for (int c = 0; c < 3; c++) {
                            sums[c] += q[j][c] * (alpha > 0 ? q[j][3] : 1);
                        }
                    }
                    uint8_t *p = &pixels[4 * (y * (size / 2) + x)];
                    for (int c = 0; c < 3; c++) {
                        p[c] = sums[c] / (alpha > 0 ? alpha : 4);
                    }
                    p[3] = alpha / 4;
                }
            }
        }
    });
    free(images);
}

static struct GpuTree {
    __strong id<MTLBuffer> vertices, indices;
    size_t num_indices, num_wood_indices;
} gpu_trees[TREE_KIND_PALM + 1][TREE_VARIANTS];

static const struct GpuTree *gpu_tree(int kind, int variant) {
    kind = kind == TREE_KIND_SNOWY_FIR ? TREE_KIND_FIR : kind;
    struct GpuTree *t = &gpu_trees[kind][variant];
    if (t->vertices == nil) {
        struct TreeMesh mesh;
        tree_mesh(kind, variant, &mesh);
        t->vertices = [mtl.device newBufferWithBytes:mesh.vertices length:mesh.num_vertices * sizeof(struct TreeVertex) options:MTLResourceStorageModeShared];
        t->indices = [mtl.device newBufferWithBytes:mesh.indices length:mesh.num_indices * sizeof(uint32_t) options:MTLResourceStorageModeShared];
        t->num_indices = mesh.num_indices;
        t->num_wood_indices = mesh.num_wood_indices;
        free(mesh.vertices);
        free(mesh.indices);
    }
    return t;
}

// Fills in what depends on the tree, and returns how many of its indices to draw
static size_t prepare_tree(const struct SceneTree *tree, float detail, struct TreeUniforms *g, const struct GpuTree **shape) {
    const struct SceneEffects *scene = &gSceneEffects;
    // Always the same for each place
    uint32_t seed = (uint32_t) lroundf(tree->position[0]) * 73856093u ^ (uint32_t) lroundf(tree->position[2]) * 19349663u;
    seed ^= seed >> 13, seed *= 0x5bd1e995u, seed ^= seed >> 15;
    *shape = gpu_tree(tree->kind, seed % TREE_VARIANTS);
    memcpy(g->position, tree->position, sizeof(tree->position));
    g->position[3] = tree->scale;
    g->turn = (seed >> 8) % 628 / 100.0f;
    g->time = state.time;
    g->camera[3] = state.blown;
    g->wind = scene->wind;
    g->wetness = scene->open_sky ? scene->wetness : 0.0f;
    g->snow = tree->kind == TREE_KIND_SNOWY_FIR ? fmaxf(scene->snow, 0.6f) : scene->snow;
    g->dust = scene->dust;
    memcpy(g->sun, scene->day.light_from, sizeof(scene->day.light_from));
    memcpy(g->lean, scene->day.lean, sizeof(scene->day.lean));
    g->kind = tree->kind;
    g->detail = tree->kind == TREE_KIND_PALM ? 1.0f : detail;
    size_t leaves = ((*shape)->num_indices - (*shape)->num_wood_indices) * fminf(g->detail + 0.01f, 1.0f);
    return (*shape)->num_wood_indices + leaves / 3 * 3;
}

static void gfx_metal_draw_tree(int index) {
    const struct SceneEffects *scene = &gSceneEffects;
    if (mtl.encoder == nil || !mtl.in_scene || !scene->valid || index >= scene->num_trees) {
        return;
    }
    @autoreleasepool {
        id<MTLRenderCommandEncoder> enc = mtl.encoder;
        const struct SceneTree *tree = &scene->trees[index];
        const struct GpuTree *shape;
        int shift = mtl.pass_sample_shift;
        if (mtl.leaves == nil) {
            make_leaves();
        }
        if (mtl.tree_pipelines[shift] == nil) {
            NSError *error = nil;
            mtl.tree_desc.rasterSampleCount = 1 << shift;
            mtl.tree_pipelines[shift] = [mtl.device newRenderPipelineStateWithDescriptor:mtl.tree_desc error:&error];
            if (mtl.tree_pipelines[shift] == nil) {
                fatal("pipeline creation failed", error);
            }
        }
        struct TreeUniforms g = { scene->near, scene->far, scene->tan_half_fov, (float) mtl.scene_color.width / mtl.scene_color.height };
        float distance = 0.0f;
        for (int a = 0; a < 3; a++) {
            for (int b = 0; b < 3; b++) {
                g.axes[a][b] = b == 2 ? -scene->axes[a][b] : scene->axes[a][b];
            }
            g.camera[a] = scene->camera[a];
            distance += (scene->camera[a] - tree->position[a]) * (scene->camera[a] - tree->position[a]);
        }
        distance = sqrtf(distance) * scene->tan_half_fov / 0.41f / fmaxf(tree->scale, 0.1f);
        size_t count = prepare_tree(tree, fminf(fmaxf(1500.0f / fmaxf(distance, 1.0f), 0.22f), 1.0f), &g, &shape);
        HdMaterial *bark = hd_textures_photo("bark_brown_02");
        g.photo = bark != nil && bark.ready;
        memcpy(g.player, scene->player, sizeof(scene->player));
        g.clear = 78.0f;
        g.samples = 1 << shift;

        [enc setRenderPipelineState:mtl.tree_pipelines[shift]];
        [enc setDepthStencilState:mtl.depth_states[1][1]];
        [enc setDepthBias:0.0f slopeScale:0.0f clamp:0.0f];
        [enc setVertexBuffer:shape->vertices offset:0 atIndex:0];
        [enc setVertexBytes:&g length:sizeof(g) atIndex:1];
        [enc setFragmentBytes:&g length:sizeof(g) atIndex:1];
        [enc setFragmentTexture:mtl.leaves atIndex:0];
        [enc setFragmentTexture:g.photo ? bark->colors[0] : mtl.white atIndex:1];
        [enc setFragmentTexture:g.photo ? bark->reliefs[0] : mtl.white atIndex:2];
        [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:count indexType:MTLIndexTypeUInt32 indexBuffer:shape->indices indexBufferOffset:0];
        bool viewport_valid = applied.viewport_valid, scissor_valid = applied.scissor_valid, scissor_empty = applied.scissor_empty;
        memset(&applied, 0, sizeof(applied));
        applied.viewport_valid = viewport_valid, applied.scissor_valid = scissor_valid, applied.scissor_empty = scissor_empty;
    }
}

// How dark the shadow of a tree is, which fades at the edge of the shadow map
static float tree_shadow_opacity(const struct SceneTree *tree) {
    const float *center = gSceneEffects.shadow_center;
    float far = fmaxf(fabsf(tree->position[0] - center[0]), fabsf(tree->position[2] - center[2]));
    return configShadows ? 0.85f * fminf(fmaxf((SHADOW_AREA + 100.0f - far) / 350.0f, 0.0f), 1.0f) : 0.0f;
}
static bool trees_have_shadows(void) {
    for (int i = 0; i < gSceneEffects.num_trees; i++) {
        if (tree_shadow_opacity(&gSceneEffects.trees[i]) > 0.0f) {
            return true;
        }
    }
    return false;
}
static void draw_tree_shadows(id<MTLRenderCommandEncoder> enc, const float shadow[4]) {
    for (int i = 0; i < gSceneEffects.num_trees; i++) {
        const struct GpuTree *shape;
        struct TreeUniforms g = { .opacity = tree_shadow_opacity(&gSceneEffects.trees[i]) };
        if (g.opacity <= 0.0f || mtl.leaves == nil) {
            continue;
        }
        size_t count = prepare_tree(&gSceneEffects.trees[i], 0.6f, &g, &shape);
        memcpy(g.shadow, shadow, sizeof(g.shadow));
        [enc setRenderPipelineState:mtl.tree_shadow_pipeline];
        [enc setVertexBuffer:shape->vertices offset:0 atIndex:0];
        [enc setVertexBytes:&g length:sizeof(g) atIndex:1];
        [enc setFragmentBytes:&g length:sizeof(g) atIndex:1];
        [enc setFragmentTexture:mtl.leaves atIndex:0];
        [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:count indexType:MTLIndexTypeUInt32 indexBuffer:shape->indices indexBufferOffset:0];
    }
}

// Leaves out the round shadows painted below trees that have a real one, and returns how many triangles are left
static size_t without_tree_shadows(float *vertices, size_t num_floats, size_t num_triangles) {
    const struct SceneEffects *scene = &gSceneEffects;
    const float aspect = (float) mtl.scene_color.width / mtl.scene_color.height;
    size_t kept = 0;
    for (size_t i = 0; i < num_triangles; i++) {
        float *v = vertices + 3 * i * num_floats, middle[3];
        memcpy(middle, scene->camera, sizeof(middle));
        for (int j = 0; j < 3; j++) {
            const float *q = v + j * num_floats;
            const float seen[3] = { q[0] * aspect * scene->tan_half_fov, q[1] * scene->tan_half_fov, q[3] };
            for (int a = 0; a < 3; a++) {
                middle[a] += (seen[0] * scene->axes[a][0] + seen[1] * scene->axes[a][1] - seen[2] * scene->axes[a][2]) / 3.0f;
            }
        }
        bool real = false;
        for (int t = 0; t < scene->num_trees && !real; t++) {
            const struct SceneTree *tree = &scene->trees[t];
            real = hypotf(middle[0] - tree->position[0], middle[2] - tree->position[2]) < 260.0f * fmaxf(tree->scale, 1.0f)
                   && fabsf(middle[1] - tree->position[1]) < 260.0f && tree_shadow_opacity(tree) > 0.4f;
        }
        if (!real) {
            memmove(vertices + 3 * kept++ * num_floats, v, 3 * num_floats * sizeof(float));
        }
    }
    return kept;
}

// Whether the level colors the first vertex green. The hills around the castle are made of the same grey texture as its walls.
static bool is_green(const float *vertex) {
    struct CCFeatures cc;
    gfx_cc_get_features(state.shader->shader_id, &cc);
    const float *color = vertex + (cc.opt_fog ? 10 : 6);
    return cc.num_inputs > 0 && color[1] > color[0] * 1.15f && color[1] > color[2] * 1.15f;
}

// Draws the triangles that were made ready, with solid bars where they are close enough. Returns false if they are something else.
static bool draw_bars(const float *vertices, size_t num_floats, size_t num_triangles) {
    GfxMetalTexture *t = state.shader->used_textures[0] ? textures[state.texture_ids[0]] : nil;
    if (!t.bars || !t.hd || !mtl.in_scene || !gSceneEffects.valid || configRelief == 0 || !state.depth_test || t.material == nil || applied.material != t.material) {
        return false;
    }
    if (t.bars_map == nil || t->bars_wrap[0] != t.wrapS || t->bars_wrap[1] != t.wrapT) {
        t.bars_map = make_bars_map(t.texture, t.wrapS, t.wrapT, &t->bars_thickest);
        t->bars_wrap[0] = t.wrapS, t->bars_wrap[1] = t.wrapT;
        if (t.bars_map == nil) {
            t.bars = NO;
            return false;
        }
    }
    const struct SceneEffects *scene = &gSceneEffects;
    struct BarsUniforms u = { scene->near, scene->far, scene->tan_half_fov, (float) mtl.scene_color.width / mtl.scene_color.height };
    u.size[0] = t.bars_map.width, u.size[1] = t.bars_map.height;
    u.thickest = t->bars_thickest;
    u.pixel = 2.0f * scene->tan_half_fov / mtl.scene_color.height;
    u.samples = 1 << mtl.pass_sample_shift;
    u.bias = state.zmode_decal ? 2e-6f : 0.0f;

    id<MTLRenderCommandEncoder> enc = mtl.encoder;
    id<MTLRenderPipelineState> flat = applied.pipeline, solid = nil;
    const size_t surface = num_floats - SURFACE_FLOATS;
    bool last = false;
    for (size_t i = 0, first = 0; i <= num_triangles; i++) {
        // Runs of triangles that are drawn in the same way
        bool near = false;
        if (i < num_triangles) {
            const float *v = vertices + 3 * i * num_floats, *p = v + surface, *q = p + num_floats, *r = q + num_floats, *camera = p + 9;
            float closest = INFINITY, a = 0.0f, b = 0.0f;
            for (int k = 0; k < 3; k++) {
                const float *c = p + k * num_floats;
                closest = fminf(closest, hypotf(hypotf(c[0] - camera[0], c[1] - camera[1]), c[2] - camera[2]));
            }
            a = hypotf(hypotf(q[0] - p[0], q[1] - p[1]), q[2] - p[2]), b = hypotf(hypotf(r[0] - p[0], r[1] - p[1]), r[2] - p[2]);
            float turns = hypotf(v[num_floats + 4] - v[4], v[num_floats + 5] - v[5]) + hypotf(v[2 * num_floats + 4] - v[4], v[2 * num_floats + 5] - v[5]);
            float thick = fminf(2.0f * t->bars_thickest / fmaxf(u.size[0], u.size[1]) * (a + b) / fmaxf(turns, 0.001f), 32.0f);
            near = thick > 1.5f * u.pixel * (closest - fmaxf(a, b) * 0.5f);
        }
        if (i > 0 && (i == num_triangles || near != last)) {
            if (last) {
                if (solid == nil) {
                    solid = shader_pipeline(state.shader, mtl.pass_sample_shift, KIND_BARS);
                    [enc setVertexBytes:&u length:sizeof(u) atIndex:1];
                    [enc setFragmentBytes:&u length:sizeof(u) atIndex:2];
                    [enc setFragmentTexture:t.bars_map atIndex:6];
                }
                [enc setRenderPipelineState:solid];
                [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:24 instanceCount:i - first baseInstance:first];
                [enc setRenderPipelineState:flat];
            } else {
                [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:3 * first vertexCount:3 * (i - first)];
            }
            first = i;
        }
        last = near;
    }
    return true;
}

static void gfx_metal_draw_triangles(float buf_vbo[], size_t buf_vbo_len, size_t buf_vbo_num_tris) {
    if (mtl.encoder == nil) {
        return;
    }
    GfxMetalTexture *texture = state.shader->used_textures[0] ? textures[state.texture_ids[0]] : nil;
    bool overgrown = false;
    if (texture.overgrown != nil) {
        overgrown = texture.railing ? false : texture.lawn != 0 ? configGrass != 0 : is_green(buf_vbo);
    }
    apply_state(overgrown);
    if (applied.scissor_empty) {
        return;
    }
    if (texture.railing && mtl.in_scene && gSceneEffects.valid && draw_railings(buf_vbo, buf_vbo_len / (3 * buf_vbo_num_tris), buf_vbo_num_tris)) {
        return;
    }

    if (texture.tree_shadow && mtl.in_scene && gSceneEffects.valid && gSceneEffects.num_trees > 0) {
        size_t num_floats = buf_vbo_len / (3 * buf_vbo_num_tris);
        buf_vbo_num_tris = without_tree_shadows(buf_vbo, num_floats, buf_vbo_num_tris);
        buf_vbo_len = 3 * buf_vbo_num_tris * num_floats;
        if (buf_vbo_num_tris == 0) {
            return;
        }
    }

    size_t size = buf_vbo_len * sizeof(float);
    id<MTLBuffer> buffer;
    size_t offset;
    memcpy(allocate_vertices(size, &buffer, &offset), buf_vbo, size);

    if (applied.vertex_buffer != buffer) {
        [mtl.encoder setVertexBuffer:buffer offset:offset atIndex:0];
        applied.vertex_buffer = buffer;
    } else {
        [mtl.encoder setVertexBufferOffset:offset atIndex:0];
    }

    if (!draw_bars(buf_vbo, buf_vbo_len / (3 * buf_vbo_num_tris), buf_vbo_num_tris)) {
        [mtl.encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3 * buf_vbo_num_tris];
    }

    if (state.caster != 0 && mtl.in_scene && gSceneEffects.valid && state.depth_test && mtl.num_caster_draws < MAX_CASTER_DRAWS) {
        struct CasterDraw *draw = &mtl.caster_draws[mtl.num_caster_draws++];
        bool holes = state.shader->used_textures[0] && state.shader->has_alpha;
        *draw = (struct CasterDraw) { buffer, holes ? texture.texture : nil, holes ? texture_sampler(texture) : nil, offset, 3 * buf_vbo_num_tris,
                                      (uint32_t) (buf_vbo_len / (3 * buf_vbo_num_tris)), state.caster };
    }

    if (configGrass != 0 && mtl.in_scene && gSceneEffects.valid && state.depth_test && state.shader->used_textures[0]
        && textures[state.texture_ids[0]].lawn != 0) {
        draw_grass(buf_vbo, buf_vbo_len / (3 * buf_vbo_num_tris), buf_vbo_num_tris, false, false);
        const bool meadow = gSceneEffects.chosen_pools && textures[state.texture_ids[0]].lawn == 1;
        if (textures[state.texture_ids[0]].lawn == 2 || meadow) {
            draw_grass(buf_vbo, buf_vbo_len / (3 * buf_vbo_num_tris), buf_vbo_num_tris, true, meadow);
        }
    }
}

/* Frame */

static NSString *const effects_source = @R"MSL(

struct Effects {
    float near, far, tan_half_fov, aspect;
    float4 haze;
    float wetness;
    int occlusion, bloom, color;
    float4 axes[3], camera;
    float4 water, shadow;
    float4 air; // Height of the water, and whether there is open sky above it
    float4 light, sun, lean;
    float4 player; // His middle
};
struct Varyings {
    float4 position [[position]];
    float2 uv;
};
constexpr sampler smooth_sampler(filter::linear, address::clamp_to_edge);

vertex Varyings screen_vertex(uint id [[vertex_id]]) {
    float2 uv = float2((id << 1) & 2, id & 2);
    return { float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0), uv };
}

static float distance_at(depth2d<float> depth, float2 uv, constant Effects &fx) {
    uint2 size = uint2(depth.get_width(), depth.get_height());
    float d = depth.read(min(uint2(max(uv, 0.0) * float2(size)), size - 1));
    return fx.near * fx.far / (fx.far - d * (fx.far - fx.near));
}
static float3 view_position(depth2d<float> depth, float2 uv, constant Effects &fx) {
    float z = distance_at(depth, uv, fx);
    // Where the pixel is that the distance comes from
    float2 size = float2(depth.get_width(), depth.get_height());
    uv = (floor(uv * size) + 0.5) / size;
    return float3((uv.x * 2.0 - 1.0) * fx.aspect * fx.tan_half_fov, (1.0 - uv.y * 2.0) * fx.tan_half_fov, 1.0) * z;
}

// The distance of one in four pixels. The search below looks at many places far apart, which is slow in the large depth.
fragment float distances_fragment(Varyings in [[stage_in]], depth2d<float> depth [[texture(0)]], constant Effects &fx [[buffer(0)]]) {
    float d = depth.read(uint2(in.position.xy) * 2);
    return fx.near * fx.far / (fx.far - d * (fx.far - fx.near));
}

// Darkens corners and where things touch the ground. Red: occlusion, green: distance for the blur.
fragment float2 occlusion_fragment(Varyings in [[stage_in]], depth2d<float> depth [[texture(0)]], texture2d<float> distances [[texture(1)]],
                                   constant Effects &fx [[buffer(0)]]) {
    // The middle of a pixel here is the border between two pixels of the depth, where rounding would pick either one
    float2 px = 1.0 / float2(depth.get_width(), depth.get_height()), uv = (floor(in.uv / px + 0.25) + 0.5) * px;
    float3 p = view_position(depth, uv, fx);
    if (p.z > fx.far * 0.6) {
        return float2(1.0, p.z);
    }
    // The smaller step on each side, so edges don't get wrong normals
    float3 l = p - view_position(depth, uv - float2(px.x, 0.0), fx), r = view_position(depth, uv + float2(px.x, 0.0), fx) - p;
    float3 u = p - view_position(depth, uv - float2(0.0, px.y), fx), d = view_position(depth, uv + float2(0.0, px.y), fx) - p;
    float3 n = normalize(cross(abs(l.z) < abs(r.z) ? l : r, abs(u.z) < abs(d.z) ? u : d));
    if (dot(n, p) > 0.0) {
        n = -n;
    }
    float angle = 6.2832 * fract(52.9829189 * fract(dot(floor(in.position.xy), float2(0.06711056, 0.00583715))));
    // What is close to the camera gets smaller shadows. Large ones would need more samples to be smooth.
    float height = 2.0 * p.z * fx.tan_half_fov, reach = min(90.0 / height, 0.08), radius = reach * height;
    float sum = 0.0;
    for (int i = 0; i < 18; i++) {
        float a = angle + i * 2.39996;
        float2 offset = float2(cos(a) / fx.aspect, sin(a)) * reach * sqrt((i + 0.5) / 18.0);
        uint2 at = min(uint2(max(uv + offset, 0.0) * 0.5 / px), uint2(distances.get_width(), distances.get_height()) - 1);
        float2 there = (float2(at * 2) + 0.5) * px;
        float3 v = float3((there.x * 2.0 - 1.0) * fx.aspect * fx.tan_half_fov, (1.0 - there.y * 2.0) * fx.tan_half_fov, 1.0) * distances.read(at).r - p;
        float len = length(v) + 0.001;
        sum += max(0.0, dot(n, v) / len - 0.12) * saturate(1.0 - len * len / (radius * radius));
    }
    return float2(saturate(1.0 - 1.7 * sum / 18.0), p.z);
}

// Average of the neighbors at a similar distance
fragment float2 occlusion_blur_fragment(Varyings in [[stage_in]], texture2d<float> occlusion [[texture(0)]]) {
    int2 center = int2(in.position.xy), last = int2(occlusion.get_width(), occlusion.get_height()) - 1;
    float z = occlusion.read(uint2(center)).g, sum = 0.0, weights = 0.0001;
    for (int y = -2; y <= 2; y++) {
        for (int x = -2; x <= 2; x++) {
            float2 s = occlusion.read(uint2(clamp(center + int2(x, y), int2(0), last))).rg;
            float w = saturate(1.0 - abs(s.g - z) / (z * 0.04 + 10.0));
            sum += s.r * w;
            weights += w;
        }
    }
    return float2(sum / weights, z);
}

fragment float4 fade_fragment(Varyings in [[stage_in]], constant float &opacity [[buffer(0)]], texture2d<float> before [[texture(0)]]) {
    return float4(before.read(uint2(in.position.xy)).rgb, 1.0 - opacity);
}

// Moves the surface back to what is behind it, so that its shading by the effects also disappears bit by bit
struct FadedDepth {
    float depth [[depth(any)]];
};
fragment FadedDepth fade_depth_fragment(Varyings in [[stage_in]], constant float &opacity [[buffer(0)]],
                                        depth2d<float> before [[texture(1)]], depth2d<float> with [[texture(2)]]) {
    uint2 pixel = uint2(in.position.xy);
    float b = before.read(pixel), w = with.read(pixel);
    if (b == w) {
        discard_fragment();
    }
    return { mix(b, w, opacity) };
}

// A small copy of the depth, to look for reflections quickly
fragment float coarse_fragment(Varyings in [[stage_in]], depth2d<float> depth [[texture(0)]]) {
    return depth.read(uint2(in.position.xy * 4.0));
}

fragment float4 bloom_fragment(Varyings in [[stage_in]], texture2d<float> scene [[texture(0)]], depth2d<float> depth [[texture(1)]],
                               constant Effects &fx [[buffer(0)]]) {
    float2 px = 1.0 / float2(scene.get_width(), scene.get_height());
    float3 c = 0.0;
    for (int i = 0; i < 4; i++) {
        c += scene.sample(smooth_sampler, in.uv + px * float2(i & 1 ? 1.0 : -1.0, i & 2 ? 1.0 : -1.0)).rgb * 0.25;
    }
    if (fx.sun.w > 0.0 && depth.sample(smooth_sampler, in.uv) < 1.0) {
        c *= fx.light.rgb;
    }
    float brightness = max(c.r, max(c.g, c.b));
    return float4(c * smoothstep(0.72, 1.0, brightness), 1.0);
}


static float3 world_position(depth2d<float> depth, uint2 pixel, constant Effects &fx) {
    float3 at = view_position(depth, (float2(pixel) + 0.5) / float2(depth.get_width(), depth.get_height()), fx);
    return fx.camera.xyz + float3(dot(at, fx.axes[0].xyz), dot(at, fx.axes[1].xyz), dot(at, fx.axes[2].xyz));
}

// The shadow map shows the casters from above, each leaning away from the sun from its lowest part on. That keeps shadows of
// what is in the air right below it, which helps to jump. Red: height of the top, green: of the ground, blue: opacity.
struct ShadowVaryings {
    float4 position [[position]];
    float2 uv;
    float3 value [[flat]];
    float height;
};
struct Caster {
    float floor, base, opacity;
    uint stride;
};
vertex ShadowVaryings shadow_vertex(uint id [[vertex_id]], const device float *data [[buffer(0)]], constant Caster &caster [[buffer(1)]],
                                    constant Effects &fx [[buffer(2)]]) {
    const device float *v = data + id * caster.stride;
    float3 at = float3(v[0] * fx.aspect * fx.tan_half_fov, v[1] * fx.tan_half_fov, v[3]);
    float3 p = fx.camera.xyz + float3(dot(at, fx.axes[0].xyz), dot(at, fx.axes[1].xyz), dot(at, fx.axes[2].xyz));
    ShadowVaryings out;
    float2 on_map = (p.xz - max(p.y - caster.base, 0.0) * fx.lean.xy - fx.shadow.xz) / fx.shadow.w;
    out.height = p.y - fx.shadow.y;
    out.position = float4(on_map.x, -on_map.y, saturate(0.5 - out.height / 20000.0), 1.0);
    out.uv = float2(v[4], v[5]);
    out.value = float3(0.0, caster.floor - fx.shadow.y, caster.opacity);
    return out;
}
fragment float4 shadow_fragment(ShadowVaryings in [[stage_in]]) {
    return float4(in.height, in.value.yz, 1.0);
}
fragment float4 shadow_holes_fragment(ShadowVaryings in [[stage_in]], texture2d<float> image [[texture(0)]], sampler s [[sampler(0)]]) {
    if (image.sample(s, in.uv).a < 0.3) {
        discard_fragment();
    }
    return float4(in.height, in.value.yz, 1.0);
}

static float shadow_at(texture2d<float> map, float3 p, bool on_caster, constant Effects &fx) {
    bool near_player = length(p.xz - fx.player.xz) < 110.0 && abs(p.y - fx.player.y) < 130.0;
    constexpr sampler s(filter::linear, mip_filter::nearest, address::clamp_to_zero);
    float size = map.get_width();
    float4 around = map.sample(s, (p.xz - fx.shadow.xz) / fx.shadow.w * 0.5 + 0.5, level(6));
    if (around.a < 0.0002) {
        return 0.0; // Most of the screen
    }
    float y = p.y - fx.shadow.y, ground = around.g / around.a, above = y - ground;
    // Towards the sun from here
    float2 at = ((p.xz - clamp(above, -200.0, 500.0) * fx.lean.xy - fx.shadow.xz) / fx.shadow.w * 0.5 + 0.5) * size - 0.5;
    float radius = clamp(1.7 + 0.007 * (around.r / around.a - y), 1.7, 3.6);
    int2 first = int2(ceil(at - radius)), last = int2(floor(at + radius));
    float sum = 0.0, weights = 0.0;
    for (int j = first.y; j <= last.y; j++) {
        for (int i = first.x; i <= last.x; i++) {
            float w = max(0.0, 1.0 - length(float2(i, j) - at) / radius);
            weights += w;
            if (i >= 0 && j >= 0 && i < int(size) && j < int(size)) {
                float4 t = map.read(uint2(i, j));
                // A caster has no shadow on itself, but trees have, and what is above the player
                float shade = !on_caster || t.b < 0.0 ? abs(t.b) : near_player && t.r > fx.player.y + 160.0 - fx.shadow.y ? t.b : 0.0;
                // Not on what is higher than the caster, nor through the ground to the floor below
                sum += w * shade * smoothstep(3.0, 12.0, t.r - y) * smoothstep(-190.0, -90.0, y - t.g);
            }
        }
    }
    return sum / max(weights, 0.001);
}

/* Footprints */

struct PrintVaryings {
    float4 position [[position]];
    uint index [[flat]];
};
// Half, with some space around the sole. Those from 8 on are round: he fell on his behind. From 16 on he slid.
static float2 print_size(float kind, float side) {
    return kind > 15.5 ? float2(46.0, side + 26.0) : kind > 7.5 ? float2(66.0, 62.0) : float2(24.0, 36.0);
}

vertex PrintVaryings print_vertex(uint id [[vertex_id]], uint index [[instance_id]], const device packed_float4 *prints [[buffer(0)]],
                                  constant Effects &fx [[buffer(1)]]) {
    const uint corners[36] = { 0, 1, 2, 2, 1, 3, 4, 6, 5, 5, 6, 7, 0, 4, 1, 1, 4, 5, 2, 3, 6, 6, 3, 7, 0, 2, 4, 4, 2, 6, 1, 5, 3, 3, 5, 7 };
    uint c = corners[id];
    float4 a = float4(prints[index * 4]), b = float4(prints[index * 4 + 1]), n = float4(prints[index * 4 + 2]);
    float3 right = cross(n.xyz, b.xyz);
    float3 p = a.xyz + right * (c & 1 ? 1.0 : -1.0) * print_size(n.w, b.w).x + b.xyz * (c & 2 ? 1.0 : -1.0) * print_size(n.w, b.w).y
               + n.xyz * (c & 4 ? 26.0 : -14.0) * (n.w > 7.5 ? 1.6 : 1.0);
    float3 d = p - fx.camera.xyz, at = d.x * fx.axes[0].xyz + d.y * fx.axes[1].xyz + d.z * fx.axes[2].xyz;
    return { float4(at.x / (fx.tan_half_fov * fx.aspect), at.y / fx.tan_half_fov, at.z * 0.5, at.z), index };
}

// More than 0 inside of the sole. The arch is on the inner side.
static float sole(float2 p, float side) {
    p.x = p.x * side + 0.13 * (1.0 - p.y * p.y);
    float toes = 1.0 - length((p - float2(0.02, 0.30)) / float2(0.64, 0.56)), heel = 1.0 - length((p - float2(0.04, -0.46)) / float2(0.50, 0.42));
    float k = saturate(0.5 + 0.5 * (toes - heel) / 0.6);
    return mix(heel, toes, k) + 0.9 * k * (1.0 - k) - 0.04;
}
// Two halves next to each other, with an uneven edge
static float behind(float2 p, float seed) {
    float l = length(p), a = 1.0 - length((p - float2(-0.27, 0.0)) / float2(0.52, 0.66)), b = 1.0 - length((p - float2(0.27, 0.0)) / float2(0.52, 0.66));
    float2 q = p / max(l, 0.001);
    float uneven = sin(q.x * 7.0 + seed) * sin(q.y * 9.0 - seed * 1.7) + 0.6 * sin(q.x * 17.0 - q.y * 13.0 + seed * 3.0);
    return max(a, b) + 0.06 * uneven * smoothstep(0.2, 0.6, l) + 0.04;
}
static float print_shape(float2 p, float side, bool round) {
    return round ? behind(p, side) : sole(p, side);
}
// Of the ground that was stepped on: pressed down inside, pushed up around it
static float print_height(float2 p, float side, float rim, bool round) {
    float f = print_shape(p, side, round), inside = smoothstep(-0.03, 0.13, f);
    float tread = round ? 0.35 * smoothstep(0.35, 0.05, f) : 0.24 * smoothstep(-0.3, 0.3, sin(p.y * 22.0)) * smoothstep(0.12, 0.25, f);
    return (tread - 1.0) * inside + rim * smoothstep(-0.38, -0.12, f) * (1.0 - smoothstep(-0.12, 0.04, f));
}

static float track_hash(float2 p) {
    p = fract(p * float2(0.1031, 0.1030) + 0.13);
    p += dot(p, p.yx + 33.33);
    return fract((p.x + p.y) * p.x * 7.13);
}
static float track_noise(float2 p) {
    float2 i = floor(p), f = p - i;
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(track_hash(i), track_hash(i + float2(1.0, 0.0)), f.x), mix(track_hash(i + float2(0.0, 1.0)), track_hash(i + 1.0), f.x), f.y);
}
// The ground after he slid over it, at x across the track and s along it. y is how much of it was touched.
static float2 track_height(float x, float s, float rim, bool feet) {
    float uneven = 5.0 * (track_noise(float2(s / 17.0, x > 0.0 ? 3.0 : 41.0)) - 0.5) + 2.4 * (track_noise(float2(s / 5.0, x > 0.0 ? 9.0 : 57.0)) - 0.5);
    // How far it is from the edge, inside of it
    float f = feet ? 5.5 - abs(abs(x) - 13.0) + 0.45 * uneven : 26.0 - abs(x) + uneven;
    float inside = smoothstep(-1.0, feet ? 4.0 : 9.0, f);
    // Scratches that go with him
    float lines = 1.1 * track_noise(float2(x / 6.5, s / 80.0)) + 0.45 * track_noise(float2(x / 1.9 + 40.0, s / 45.0)) + 0.35 * track_noise(float2(x / 5.0 + 90.0, s / 7.0)) - 0.95;
    float lumps = 0.55 + 0.9 * track_noise(float2(s / 9.0, x / 6.0 + 20.0));
    float pushed = rim * lumps * smoothstep(-11.0, -5.0, f) * (1.0 - smoothstep(-4.0, 1.5, f));
    return float2((0.30 * lines - (feet ? 0.8 : 0.72 + 0.16 * cos(x * 0.12))) * inside + pushed, inside);
}
static float4 slid(float4 scene, float2 p, float up, float strength, float4 b, float kind_, float4 e, float3 right, constant Effects &fx) {
    bool feet = kind_ > 23.5;
    int kind = int(kind_ + 0.5) & 7;
    strength *= smoothstep(-20.0, -10.0, up) * (1.0 - smoothstep(20.0, 34.0, up)) * scene.a;
    // Pieces touch each other without a gap, and none is drawn twice
    if (strength <= 0.0 || abs(p.x) > 45.0 || p.y < -b.w + e.x * p.x || p.y >= b.w + e.y * p.x) {
        return scene;
    }
    float3 c = scene.rgb;
    if (kind == 1 && min3(c.r, c.g, c.b) < 0.3) {
        return scene; // Not on snow
    }
    float s = e.z + p.y + b.w;
    int ends = int(e.w + 0.5);
    float from = ends & 1 ? p.y + b.w : 1000.0, to = ends & 2 ? b.w - p.y : 1000.0, end = min(from, to) - abs(p.x) * abs(p.x) / 45.0;
    strength *= smoothstep(-6.0, min(26.0, 2.0 * b.w - 1.0), end); // Also of short pieces the other end is whole
    //                        sand  snow  grass earth mud
    const float darks[5] = { 0.26, 0.20, 0.13, 0.17, 0.42 }, reliefs[5] = { 0.50, 0.40, 0.16, 0.26, 0.46 }, rims[5] = { 0.60, 0.55, 0.0, 0.22, 0.6 };
    const float3 tints[5] = { float3(1.0, 0.93, 0.84), float3(0.97, 0.99, 1.025), float3(1.02, 1.0, 0.72), float3(1.0, 0.95, 0.88), float3(1.0, 0.84, 0.66) };
    const float step_ = 1.2;
    float2 h = track_height(p.x, s, rims[kind], feet);
    float2 slope = float2(track_height(p.x + step_, s, rims[kind], feet).x - h.x, track_height(p.x, s + step_, rims[kind], feet).x - h.x) / step_;
    float light = clamp(-dot(slope, float2(dot(fx.sun.xyz, right), dot(fx.sun.xyz, b.xyz))) * 5.0, -1.0, 1.0);
    float inside = h.y;
    float3 made = c * mix(float3(1.0), tints[kind] * (1.0 - darks[kind]), inside) * (1.0 + reliefs[kind] * light);
    // Whatever the light: what was pushed aside is brighter, and the sides of the groove get less of the sky
    made *= 1.0 + 0.9 * reliefs[kind] * max(h.x, 0.0) - 0.45 * reliefs[kind] * smoothstep(0.0, 0.25, inside) * (1.0 - smoothstep(0.35, 0.95, inside));
    made *= 1.0 + 0.5 * reliefs[kind] * clamp(h.x + 0.80, -0.2, 0.2) * inside;
    float3 earth = float3(0.42, 0.27, 0.15) * (0.25 + 1.1 * dot(c, float3(0.3, 0.6, 0.1)));
    if (kind == 4) {
        float soft = smoothstep(0.02, 0.12, max(c.g - c.b, c.r - c.b)); // Not on grey stones
        made = mix(made, earth * (1.0 + 0.6 * light), 0.80 * soft * saturate(inside + 0.7 * smoothstep(0.1, 0.4, h.x)));
        made += float3(0.09, 0.105, 0.12) * inside * smoothstep(-0.62, -0.90, h.x); // Water in the deepest places
    } else if (kind == 2) {
        // Blades that lie in one direction shine in stripes, and some earth shows between them
        float stripes = track_noise(float2(p.x / 2.2, s / 70.0)), torn = track_noise(float2(p.x / 9.0, s / 38.0 + 60.0));
        made *= 1.0 + 0.30 * (stripes - 0.45) * inside;
        made = mix(made, earth, (feet ? 0.75 : 0.62) * inside * smoothstep(0.52, 0.80, torn));
    } else if (kind == 3) {
        made = mix(made, made * float3(1.16, 1.13, 1.08), inside * smoothstep(0.55, 0.8, track_noise(float2(p.x / 4.0, s / 50.0)))); // Dry earth below
    }
    return float4(mix(c, made, strength), scene.a);
}

fragment float4 print_fragment(PrintVaryings in [[stage_in]], float4 scene [[color(0)]], depth2d<float> depth [[texture(0)]],
                               const device packed_float4 *prints [[buffer(0)]], constant Effects &fx [[buffer(1)]]) {
    float4 a = float4(prints[in.index * 4]), b = float4(prints[in.index * 4 + 1]), n = float4(prints[in.index * 4 + 2]);
    float3 right = cross(n.xyz, b.xyz), d = world_position(depth, uint2(in.position.xy), fx) - a.xyz;
    if (n.w > 15.5) {
        return slid(scene, float2(dot(d, right), dot(d, b.xyz)), dot(d, n.xyz), a.w, b, n.w, float4(prints[in.index * 4 + 3]), right, fx);
    }
    float2 p = float2(dot(d, right), dot(d, b.xyz)) / print_size(n.w, b.w);
    bool round = n.w > 7.5;
    float up = dot(d, n.xyz) / (round ? 1.6 : 1.0), strength = a.w * smoothstep(-14.0, -8.0, up) * (1.0 - smoothstep(18.0, 26.0, up)) * scene.a;
    if (max(abs(p.x), abs(p.y)) >= 1.0 || strength <= 0.0) {
        return scene;
    }
    int kind = int(n.w + 0.5) & 7;
    float f = print_shape(p, b.w, round), inside = smoothstep(0.0, 0.10, f);
    float3 c = scene.rgb;
    if (kind == 1 && min3(c.r, c.g, c.b) < 0.3) {
        return scene; // Not on snow
    }
    //                        sand  snow  grass earth mud
    const float darks[5] = { 0.30, 0.24, 0.24, 0.20, 0.52 }, reliefs[5] = { 0.42, 0.34, 0.0, 0.16, 0.40 }, rims[5] = { 0.45, 0.40, 0.0, 0.15, 0.5 };
    const float3 tints[5] = { float3(1.0, 0.92, 0.82), float3(0.93, 0.98, 1.06), float3(1.0, 1.0, 0.8), float3(1.0, 0.95, 0.88), float3(1.0, 0.82, 0.62) };
    float e = 0.045, h = print_height(p, b.w, rims[kind], round);
    float2 slope = float2(print_height(p + float2(e, 0.0), b.w, rims[kind], round) - h, print_height(p + float2(0.0, e), b.w, rims[kind], round) - h) / e;
    float3 sun = fx.sun.xyz;
    float light = clamp(-dot(slope, float2(dot(sun, right), dot(sun, b.xyz))) * 0.25, -1.0, 1.0);
    float3 made = c * mix(float3(1.0), tints[kind] * (1.0 - darks[kind]), inside) * (1.0 + reliefs[kind] * light);
    if (kind == 4) {
        // The earth shows, and some water stays in the deepest places
        float3 earth = float3(0.42, 0.27, 0.15) * (0.25 + 1.1 * dot(c, float3(0.3, 0.6, 0.1)));
        float soft = smoothstep(0.02, 0.12, max(c.g - c.b, c.r - c.b)); // Not on grey stones
        made = mix(made, earth * (1.0 + 0.5 * light), 0.75 * soft * smoothstep(-0.25, 0.05, f));
        made += float3(0.10, 0.12, 0.14) * smoothstep(0.3, 0.55, f);
    } else if (kind == 2 && round) {
        // Some earth between the flat blades
        float3 earth = float3(0.40, 0.27, 0.14) * (0.25 + 1.1 * dot(c, float3(0.3, 0.6, 0.1)));
        made = mix(made, earth, 0.42 * smoothstep(0.02, 0.35, f));
    }
    return float4(mix(c, made, strength), scene.a);
}

fragment float4 final_fragment(Varyings in [[stage_in]], constant Effects &fx [[buffer(0)]],
                               texture2d<float> scene [[texture(0)]], depth2d<float> depth [[texture(1)]],
                               texture2d<float> occlusion [[texture(2)]], texture2d<float> bloom [[texture(3)]],
                               texture2d<float> shadow_map [[texture(4)]]) {
    uint2 pixel = uint2(in.position.xy);
    if (fx.water.a > 0.0) {
        // Light bends in moving water
        float t = fx.camera.w;
        float2 size = float2(scene.get_width(), scene.get_height()), at = in.position.xy / size.y * 9.0;
        float2 wave = float2(sin(at.y * 1.7 + t * 1.6) + sin(at.y * 0.9 - t * 1.1), sin(at.x * 1.4 + t * 1.3)) * size.y * 0.0011;
        pixel = uint2(clamp(in.position.xy + wave, float2(0.0), size - 1.0));
    }
    float4 drawn = scene.read(pixel);
    float3 c = drawn.rgb;
    float raw_depth = depth.read(pixel);
    float z = fx.near * fx.far / (fx.far - raw_depth * (fx.far - fx.near));

    if (fx.shadow.w > 0.0 && raw_depth < 1.0) {
        bool on_caster = drawn.a < 0.02;
        float amount = on_caster ? 1.0 : drawn.a;
        if (drawn.a > 0.0 && drawn.a < 0.95) {
            // The edge of a caster, or else water
            uint2 last = uint2(scene.get_width(), scene.get_height()) - 1;
            for (int i = 0; i < 4; i++) {
                int2 side = int2(i & 1 ? 1 : -1, 0);
                amount = scene.read(min(uint2(int2(pixel) + (i & 2 ? side : side.yx)), last)).a == 0.0 ? 1.0 : amount;
            }
        }
        c *= mix(float3(1.0), float3(0.40, 0.42, 0.49), shadow_at(shadow_map, world_position(depth, pixel, fx), on_caster, fx) * amount * (on_caster ? 0.85 : 1.0) * fx.light.w);
    }
    if (raw_depth < 1.0) {
        c *= fx.light.rgb;
    }
    if (fx.occlusion && raw_depth < 1.0) {
        // Between the nearest ones, but only those at a similar distance
        float2 place = in.uv * float2(occlusion.get_width(), occlusion.get_height()) - 0.5, part = fract(place);
        int2 center = int2(floor(place));
        int2 last = int2(occlusion.get_width(), occlusion.get_height()) - 1;
        float sum = 0.0, weights = 0.0001;
        for (int y = 0; y <= 1; y++) {
            for (int x = 0; x <= 1; x++) {
                float2 s = occlusion.read(uint2(clamp(center + int2(x, y), int2(0), last))).rg;
                float w = saturate(1.0 - abs(s.g - z) / (z * 0.04 + 10.0)) * (0.02 + (x ? part.x : 1.0 - part.x) * (y ? part.y : 1.0 - part.y));
                sum += s.r * w;
                weights += w;
            }
        }
        if (weights > 0.002) {
            // Water hides the corners of the ground. The edges of objects also have some alpha, but only one pixel of it.
            float ground = drawn.a;
            for (int i = 0; i < 4; i++) {
                int2 at = clamp(int2(pixel) + int2(i < 2 ? i * 4 - 2 : 0, i < 2 ? 0 : i * 4 - 10), int2(0), int2(scene.get_width(), scene.get_height()) - 1);
                float a = scene.read(uint2(at)).a;
                ground = a < 0.03 || a > 0.97 ? 1.0 : ground;
            }
            c *= mix(1.0, sum / weights, ground < 0.03 ? 1.0 : ground);
        }
    }
    if (fx.water.a > 0.0) {
        float3 at = view_position(depth, (float2(pixel) + 0.5) / float2(scene.get_width(), scene.get_height()), fx);
        float3 world = fx.camera.xyz + float3(dot(at, fx.axes[0].xyz), dot(at, fx.axes[1].xyz), dot(at, fx.axes[2].xyz));
        if (raw_depth < 1.0) {
            c *= 0.94 + 0.55 * caustics(world.xz + world.y * 0.4, fx.camera.w) * exp(-z / 2600.0);
        }
        float murky = 0.8 * (1.0 - exp(-z / 5200.0));
        c = mix(c * mix(float3(1.0), fx.water.rgb / max(fx.water.g, fx.water.b), 0.3), fx.water.rgb, murky);
        // Light that comes down between the waves
        float3 ray = world - fx.camera.xyz;
        float far = length(ray), reach = min(far, 2400.0), sum = 0.0;
        ray /= max(far, 0.001);
        float dither = fract(52.9829189 * fract(dot(floor(in.position.xy), float2(0.06711056, 0.00583715))));
        for (int i = 0; i < 6; i++) {
            float t = reach * (float(i) + dither) / 6.0;
            float3 p = fx.camera.xyz + ray * t;
            float below = fx.air.x - p.y;
            if (below > 0.0) {
                float2 top = p.xz + float2(0.65, 0.63) * below;
                float a = water_noise(top / 125.0 + fx.camera.w * float2(0.10, 0.07)).x, b = water_noise(top / 74.0 - fx.camera.w * float2(0.08, 0.12) + 5.0).x;
                sum += smoothstep(0.05, 0.75, a + 0.6 * b) * exp(-below / 1900.0 - t / 1500.0);
            }
        }
        c += (fx.water.rgb * 0.7 + float3(0.10, 0.13, 0.13)) * sum / 6.0 * (fx.air.y > 0.0 ? 2.0 : 1.5);
    } else if (fx.haze.a > 0.0 && raw_depth < 1.0) {
        float amount = z * fx.haze.a;
        c = mix(c, fx.haze.rgb, 0.7 * (1.0 - exp(-amount * sqrt(amount))));
    }
    if (fx.bloom) {
        c += bloom.sample(smooth_sampler, in.uv).rgb * 0.28 * (1.0 - c);
    }
    if (fx.wetness > 0.0 && fx.water.a == 0.0) {
        float grey = dot(c, float3(0.299, 0.587, 0.114));
        c = mix(c, grey * float3(0.80, 0.85, 0.92), (raw_depth < 1.0 ? 0.42 : 0.78) * fx.wetness); // Mostly the sky
    }
    if (fx.color) {
        // A little more contrast and color, without making strong colors stronger
        float grey = dot(c, float3(0.299, 0.587, 0.114));
        float saturation = max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b));
        c = saturate(mix(float3(grey), c, 1.0 + 0.22 * (1.0 - saturation)));
        c = mix(c, c * c * (3.0 - 2.0 * c), 0.25 * smoothstep(0.05, 0.4, grey)); // Dark places stay readable
    }
    return float4(c, 1.0);
}

fragment float4 copy_fragment(Varyings in [[stage_in]], texture2d<float> image [[texture(0)]]) {
    return image.read(uint2(in.position.xy));
}
)MSL";

static id<MTLRenderPipelineState> screen_pipeline(id<MTLLibrary> library, NSString *fragment, MTLPixelFormat format, bool depth, int samples) {
    NSError *error = nil;
    MTLRenderPipelineDescriptor *desc = [MTLRenderPipelineDescriptor new];
    desc.label = fragment;
    desc.vertexFunction = [library newFunctionWithName:@"screen_vertex"];
    desc.fragmentFunction = [library newFunctionWithName:fragment];
    desc.colorAttachments[0].pixelFormat = format;
    desc.depthAttachmentPixelFormat = depth ? DEPTH_FORMAT : MTLPixelFormatInvalid;
    desc.rasterSampleCount = samples;
    id<MTLRenderPipelineState> pipeline = [mtl.device newRenderPipelineStateWithDescriptor:desc error:&error];
    if (pipeline == nil) {
        fatal("pipeline creation failed", error);
    }
    return pipeline;
}

static id<MTLTexture> new_target(MTLPixelFormat format, NSUInteger width, NSUInteger height, int samples, MTLTextureUsage usage);

static void init_effects(void) {
    NSError *error = nil;
    id<MTLLibrary> library = [mtl.device newLibraryWithSource:[NSString stringWithFormat:@"#include <metal_stdlib>\nusing namespace metal;\n%@%@", waves_source, effects_source] options:nil error:&error];
    if (library == nil) {
        fatal("shader compilation failed", error);
    }
    for (int holes = 0; holes < 2; holes++) {
        MTLRenderPipelineDescriptor *desc = [MTLRenderPipelineDescriptor new];
        desc.label = @"shadow";
        desc.vertexFunction = [library newFunctionWithName:@"shadow_vertex"];
        desc.fragmentFunction = [library newFunctionWithName:holes ? @"shadow_holes_fragment" : @"shadow_fragment"];
        desc.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA16Float;
        desc.depthAttachmentPixelFormat = DEPTH_FORMAT;
        mtl.shadow_pipelines[holes] = [mtl.device newRenderPipelineStateWithDescriptor:desc error:&error];
    }
    MTLRenderPipelineDescriptor *print_desc = [MTLRenderPipelineDescriptor new];
    print_desc.label = @"footprints";
    print_desc.vertexFunction = [library newFunctionWithName:@"print_vertex"];
    print_desc.fragmentFunction = [library newFunctionWithName:@"print_fragment"];
    print_desc.colorAttachments[0].pixelFormat = COLOR_FORMAT;
    mtl.print_pipeline = [mtl.device newRenderPipelineStateWithDescriptor:print_desc error:&error];
    if (mtl.shadow_pipelines[0] == nil || mtl.shadow_pipelines[1] == nil || mtl.print_pipeline == nil) {
        fatal("pipeline creation failed", error);
    }
    MTLDepthStencilDescriptor *nearest = [MTLDepthStencilDescriptor new];
    nearest.depthCompareFunction = MTLCompareFunctionLess;
    nearest.depthWriteEnabled = YES;
    mtl.shadow_depth_state = [mtl.device newDepthStencilStateWithDescriptor:nearest];
    MTLTextureDescriptor *map = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float
                                                                                   width:SHADOW_MAP_SIZE height:SHADOW_MAP_SIZE mipmapped:YES];
    map.mipmapLevelCount = 7;
    map.storageMode = MTLStorageModePrivate;
    map.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    mtl.shadow_map = [mtl.device newTextureWithDescriptor:map];
    mtl.shadow_depth = new_target(DEPTH_FORMAT, SHADOW_MAP_SIZE, SHADOW_MAP_SIZE, 1, MTLTextureUsageRenderTarget);
    gCanCastShadows = true;
    mtl.occlusion_pipeline = screen_pipeline(library, @"occlusion_fragment", MTLPixelFormatRG16Float, false, 1);
    mtl.distances_pipeline = screen_pipeline(library, @"distances_fragment", MTLPixelFormatR32Float, false, 1);
    mtl.occlusion_blur_pipeline = screen_pipeline(library, @"occlusion_blur_fragment", MTLPixelFormatRG16Float, false, 1);
    mtl.coarse_pipeline = screen_pipeline(library, @"coarse_fragment", MTLPixelFormatR32Float, false, 1);
    mtl.bloom_pipeline = screen_pipeline(library, @"bloom_fragment", MTLPixelFormatRGBA8Unorm, false, 1);
    for (int smooth = 0; smooth < 2; smooth++) {
        mtl.final_pipelines[smooth] = screen_pipeline(library, @"final_fragment", COLOR_FORMAT, true, smooth ? 1 << HUD_SAMPLE_SHIFT : 1);
        mtl.copy_pipelines[smooth] = screen_pipeline(library, @"copy_fragment", COLOR_FORMAT, true, smooth ? 1 << HUD_SAMPLE_SHIFT : 1);
    }
    mtl.compose_pipeline = screen_pipeline(library, @"final_fragment", COLOR_FORMAT, false, 1);
    for (int depth = 0; depth < 2; depth++) {
        MTLRenderPipelineDescriptor *desc = mtl.fade_descs[depth] = [MTLRenderPipelineDescriptor new];
        desc.label = depth ? @"fade depth" : @"fade";
        desc.vertexFunction = [library newFunctionWithName:@"screen_vertex"];
        desc.fragmentFunction = [library newFunctionWithName:depth ? @"fade_depth_fragment" : @"fade_fragment"];
        desc.depthAttachmentPixelFormat = DEPTH_FORMAT;
        MTLRenderPipelineColorAttachmentDescriptor *color = desc.colorAttachments[0];
        color.pixelFormat = COLOR_FORMAT;
        color.writeMask = depth ? MTLColorWriteMaskNone : MTLColorWriteMaskRed | MTLColorWriteMaskGreen | MTLColorWriteMaskBlue;
        color.blendingEnabled = !depth;
        color.sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
        color.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
    }
    MTLDepthStencilDescriptor *always = [MTLDepthStencilDescriptor new];
    always.depthCompareFunction = MTLCompareFunctionAlways;
    always.depthWriteEnabled = YES;
    mtl.depth_always = [mtl.device newDepthStencilStateWithDescriptor:always];
    gCanFadeObjects = true;
    mtl.blur = [[MPSImageGaussianBlur alloc] initWithDevice:mtl.device sigma:7.0f];
    mtl.blur.edgeMode = MPSImageEdgeModeClamp;
}

static id<MTLTexture> new_target(MTLPixelFormat format, NSUInteger width, NSUInteger height, int samples, MTLTextureUsage usage) {
    MTLTextureDescriptor *desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format
                                                                                    width:MAX(width, 1)
                                                                                   height:MAX(height, 1)
                                                                                mipmapped:NO];
    if (samples > 1) {
        desc.textureType = MTLTextureType2DMultisample;
        desc.sampleCount = samples;
    }
    // What is only needed while a pass is drawn can stay in the GPU's tile memory
    desc.storageMode = usage == MTLTextureUsageRenderTarget ? MTLStorageModeMemoryless : MTLStorageModePrivate;
    desc.usage = usage;
    return [mtl.device newTextureWithDescriptor:desc];
}

// Storms over the water can be too much for 60 frames per second. The scene then gets a little smaller, but not the text.
static _Atomic double last_gpu_time;
static const float spare_scales[] = { 1.0f, 0.9f, 0.8f };
static int spare_level;

static void keep_frame_rate(void) {
    static double average, last_change, patience = 15.0;
    static int frames;
    static bool went_back;
    double now = CACurrentMediaTime(), time = last_gpu_time;

    if (configFrameRate == 0 || !gSceneEffects.valid) {
        average = 0.0;
        frames = 0;
        if (configFrameRate == 0) {
            spare_level = 0;
        }
        return;
    }
    average = frames == 0 ? time : average + (time - average) * 0.05;
    if (++frames < 60) {
        return; // The first ones after a change say little
    }
    if (average > 0.0161 && spare_level < 2) {
        if (went_back && now - last_change < 10.0) {
            patience = fmin(patience * 2.0, 240.0); // It was too early to go back
        }
        spare_level++;
        went_back = false;
    } else if (spare_level > 0 && average < 0.0150 && now - last_change > patience) {
        spare_level--;
        went_back = true;
    } else {
        return;
    }
    last_change = now;
    frames = 0;
}

static bool scale_scene(NSUInteger *width, NSUInteger *height) {
    static const float scales[] = { 1.0f, 0.75f, 0.6f, 0.5f };
    float scale = scales[configResolution <= 3 ? configResolution : 1] * spare_scales[spare_level];
    // Small windows need all of their pixels
    if (*height > 1000) {
        if (@available(macOS 13.0, *)) {
            if ([MTLFXSpatialScalerDescriptor supportsDevice:mtl.device]) {
                *width = lroundf(*width * scale), *height = lroundf(*height * scale);
                return true;
            }
        }
    }
    return false;
}

bool gfx_metal_get_scene_size(uint32_t *width, uint32_t *height) {
    gfx_sdl.get_dimensions(width, height);
    NSUInteger w = *width, h = *height;
    bool can_scale = scale_scene(&w, &h);
    *width = (uint32_t) w;
    *height = (uint32_t) h;
    return can_scale;
}

static void update_targets(id<MTLTexture> drawable) {
    NSUInteger width = drawable.width, height = drawable.height;
    keep_frame_rate();
    // Menus and the choice of stars have their text in the scene
    if (gSceneEffects.valid) {
        scale_scene(&width, &height);
    }
    int shift = configAntialiasing >= 4 ? 2 : configAntialiasing >= 2 ? 1 : 0;
    const MTLTextureUsage target = MTLTextureUsageRenderTarget, read = MTLTextureUsageShaderRead;

    if (mtl.scene_color == nil || mtl.scene_color.width != width || mtl.scene_color.height != height) {
        mtl.scene_color = new_target(COLOR_FORMAT, width, height, 1, target | read);
        mtl.scene_depth = new_target(DEPTH_FORMAT, width, height, 1, target | read);
        mtl.occlusion = new_target(MTLPixelFormatRG16Float, width / 2, height / 2, 1, target | read);
        mtl.rough_occlusion = new_target(MTLPixelFormatRG16Float, width / 2, height / 2, 1, target | read);
        mtl.distances = new_target(MTLPixelFormatR32Float, width / 2, height / 2, 1, target | read);
        mtl.bloom_source = new_target(MTLPixelFormatRGBA8Unorm, width / 4, height / 4, 1, target | read);
        mtl.bloom = new_target(MTLPixelFormatRGBA8Unorm, width / 4, height / 4, 1, read | MTLTextureUsageShaderWrite);
        mtl.multisample_color = nil;
        mtl.behind_color = mtl.behind_depth = nil;
        mtl.before_color = mtl.before_depth = mtl.fading_depth = nil;
    }
    const bool smooth = configAntialiasing >= 2 && configHudModels;
    if (mtl.depth_texture == nil || mtl.depth_texture.width != drawable.width || mtl.depth_texture.height != drawable.height || (mtl.hud_color != nil) != smooth) {
        const int samples = smooth ? 1 << HUD_SAMPLE_SHIFT : 1;
        mtl.depth_texture = new_target(DEPTH_FORMAT, drawable.width, drawable.height, samples, target);
        mtl.hud_color = smooth ? new_target(COLOR_FORMAT, drawable.width, drawable.height, samples, target) : nil;
    }
    if (width == drawable.width && height == drawable.height) {
        mtl.composed = nil;
    } else if (mtl.composed == nil || mtl.composed.width != width || mtl.composed.height != height
               || mtl.enlarged.width != drawable.width || mtl.enlarged.height != drawable.height) {
        if (@available(macOS 13.0, *)) {
            MTLFXSpatialScalerDescriptor *desc = [MTLFXSpatialScalerDescriptor new];
            desc.inputWidth = width;
            desc.inputHeight = height;
            desc.outputWidth = drawable.width;
            desc.outputHeight = drawable.height;
            desc.colorTextureFormat = desc.outputTextureFormat = COLOR_FORMAT;
            desc.colorProcessingMode = MTLFXSpatialScalerColorProcessingModePerceptual;
            mtl.scaler = [desc newSpatialScalerWithDevice:mtl.device];
            mtl.composed = new_target(COLOR_FORMAT, width, height, 1, target | read | mtl.scaler.colorTextureUsage);
            mtl.enlarged = new_target(COLOR_FORMAT, drawable.width, drawable.height, 1, read | mtl.scaler.outputTextureUsage);
            mtl.scaler.colorTexture = mtl.composed;
            mtl.scaler.outputTexture = mtl.enlarged;
        }
    }
    bool keep = mtl.water_wanted || gSceneEffects.fading;
    if (mtl.water_wanted && mtl.behind_color == nil) {
        mtl.behind_color = new_target(COLOR_FORMAT, width, height, 1, read);
        mtl.behind_depth = new_target(DEPTH_FORMAT, width, height, 1, read);
        mtl.behind_coarse = new_target(MTLPixelFormatR32Float, width / 4, height / 4, 1, target | read);
    }
    if (shift == 0) {
        mtl.multisample_color = mtl.multisample_depth = nil;
    } else if (mtl.multisample_color == nil || mtl.sample_shift != shift || mtl.can_continue != keep) {
        // Read is not needed, but keeps them out of tile memory
        MTLTextureUsage usage = keep ? target | read : target;
        mtl.multisample_color = new_target(COLOR_FORMAT, width, height, 1 << shift, usage);
        mtl.multisample_depth = new_target(DEPTH_FORMAT, width, height, 1 << shift, usage);
    }
    mtl.sample_shift = shift;
    mtl.can_continue = keep;
    mtl.water_wanted = false;
    mtl.behind_copied = false;
    mtl.fading = false;
    if (gSceneEffects.fading && mtl.before_color == nil) {
        mtl.before_color = new_target(COLOR_FORMAT, width, height, 1, read);
        mtl.before_depth = new_target(DEPTH_FORMAT, width, height, 1, read);
        mtl.fading_depth = new_target(DEPTH_FORMAT, width, height, 1, read);
    }
}

static id<MTLRenderCommandEncoder> screen_pass(id<MTLTexture> target);

static void begin_scene_pass(MTLLoadAction load) {
    bool multisample = mtl.sample_shift > 0;
    // Decided at the end when the scene might go on in another pass
    MTLStoreAction store = !multisample ? MTLStoreActionStore : mtl.can_continue ? MTLStoreActionUnknown : MTLStoreActionMultisampleResolve;
    MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = multisample ? mtl.multisample_color : mtl.scene_color;
    pass.colorAttachments[0].resolveTexture = multisample ? mtl.scene_color : nil;
    pass.colorAttachments[0].loadAction = load;
    pass.colorAttachments[0].storeAction = store;
    pass.colorAttachments[0].clearColor = MTLClearColorMake(0.0, 0.0, 0.0, 1.0);
    pass.depthAttachment.texture = multisample ? mtl.multisample_depth : mtl.scene_depth;
    pass.depthAttachment.resolveTexture = multisample ? mtl.scene_depth : nil;
    pass.depthAttachment.loadAction = load;
    pass.depthAttachment.storeAction = store;
    pass.depthAttachment.clearDepth = 1.0;
    mtl.encoder = [mtl.command_buffer renderCommandEncoderWithDescriptor:pass];
    memset(&applied, 0, sizeof(applied));
}

static void end_scene_pass(MTLStoreAction store) {
    if (mtl.sample_shift > 0 && mtl.can_continue) {
        [mtl.encoder setColorStoreAction:store atIndex:0];
        [mtl.encoder setDepthStoreAction:store];
    }
    [mtl.encoder endEncoding];
}

// Water needs to read what is behind it, which is not possible in the pass that draws it
static void copy_behind_water(void) {
    @autoreleasepool {
        end_scene_pass(MTLStoreActionStoreAndMultisampleResolve);
        id<MTLBlitCommandEncoder> blit = [mtl.command_buffer blitCommandEncoder];
        [blit copyFromTexture:mtl.scene_color toTexture:mtl.behind_color];
        [blit copyFromTexture:mtl.scene_depth toTexture:mtl.behind_depth];
        [blit endEncoding];
        id<MTLRenderCommandEncoder> enc = screen_pass(mtl.behind_coarse);
        [enc setRenderPipelineState:mtl.coarse_pipeline];
        [enc setFragmentTexture:mtl.behind_depth atIndex:0];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [enc endEncoding];
        mtl.behind_copied = true;
        begin_scene_pass(MTLLoadActionLoad);
    }
}

static id<MTLRenderCommandEncoder> screen_pass(id<MTLTexture> target) {
    MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = target;
    pass.colorAttachments[0].loadAction = MTLLoadActionDontCare;
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    return [mtl.command_buffer renderCommandEncoderWithDescriptor:pass];
}

// An object that is partly see-through is drawn solid, and then mixed with the scene from before it. That way neither
// its inside nor the order of its layers can be seen.
static void gfx_metal_fade_begin(void) {
    if (mtl.encoder == nil || !mtl.in_scene || !mtl.can_continue || mtl.before_color == nil) {
        return;
    }
    @autoreleasepool {
        end_scene_pass(MTLStoreActionStoreAndMultisampleResolve);
        id<MTLBlitCommandEncoder> blit = [mtl.command_buffer blitCommandEncoder];
        [blit copyFromTexture:mtl.scene_color toTexture:mtl.before_color];
        [blit copyFromTexture:mtl.scene_depth toTexture:mtl.before_depth];
        [blit endEncoding];
        begin_scene_pass(MTLLoadActionLoad);
        mtl.fading = true;
    }
}

static void gfx_metal_set_caster(int index) {
    state.caster = mtl.in_scene && index < gSceneEffects.num_casters ? index : 0;
}

static void gfx_metal_set_player(int part) {
    state.player = part;
    applied.player_valid = false;
}

static void gfx_metal_fade_end(float opacity) {
    if (!mtl.fading) {
        return;
    }
    mtl.fading = false;
    @autoreleasepool {
        end_scene_pass(MTLStoreActionStoreAndMultisampleResolve);
        id<MTLBlitCommandEncoder> blit = [mtl.command_buffer blitCommandEncoder];
        [blit copyFromTexture:mtl.scene_depth toTexture:mtl.fading_depth];
        [blit endEncoding];
        begin_scene_pass(MTLLoadActionLoad);

        int shift = mtl.pass_sample_shift;
        [mtl.encoder setFragmentBytes:&opacity length:sizeof(opacity) atIndex:0];
        [mtl.encoder setFragmentTexture:mtl.before_color atIndex:0];
        [mtl.encoder setFragmentTexture:mtl.before_depth atIndex:1];
        [mtl.encoder setFragmentTexture:mtl.fading_depth atIndex:2];
        for (int depth = 0; depth < 2; depth++) {
            if (mtl.fade_pipelines[depth][shift] == nil) {
                NSError *error = nil;
                mtl.fade_descs[depth].rasterSampleCount = 1 << shift;
                mtl.fade_pipelines[depth][shift] = [mtl.device newRenderPipelineStateWithDescriptor:mtl.fade_descs[depth] error:&error];
                if (mtl.fade_pipelines[depth][shift] == nil) {
                    fatal("pipeline creation failed", error);
                }
            }
            [mtl.encoder setRenderPipelineState:mtl.fade_pipelines[depth][shift]];
            [mtl.encoder setDepthStencilState:depth ? mtl.depth_always : mtl.depth_states[0][0]];
            [mtl.encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        }
        memset(&applied, 0, sizeof(applied));
    }
}

#include "gfx_metal_particles.h"
#include "gfx_metal_sky.h"
#include "gfx_metal_lamps.h"

static void draw_shadow_map(const struct EffectUniforms *fx) {
    MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = mtl.shadow_map;
    pass.colorAttachments[0].loadAction = MTLLoadActionClear;
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    pass.colorAttachments[0].clearColor = MTLClearColorMake(0.0, 0.0, 0.0, 0.0);
    pass.depthAttachment.texture = mtl.shadow_depth;
    pass.depthAttachment.loadAction = MTLLoadActionClear;
    pass.depthAttachment.storeAction = MTLStoreActionDontCare;
    pass.depthAttachment.clearDepth = 1.0;
    id<MTLRenderCommandEncoder> enc = [mtl.command_buffer renderCommandEncoderWithDescriptor:pass];
    [enc setDepthStencilState:mtl.shadow_depth_state];
    [enc setVertexBytes:fx length:sizeof(*fx) atIndex:2];
    for (int i = 0; i < mtl.num_caster_draws; i++) {
        const struct CasterDraw *draw = &mtl.caster_draws[i];
        const struct SceneCaster *caster = &gSceneEffects.casters[draw->caster];
        struct { float floor, base, opacity; uint32_t stride; } u = { caster->floor, caster->base, caster->opacity, draw->stride };
        [enc setRenderPipelineState:mtl.shadow_pipelines[draw->texture != nil]];
        [enc setVertexBuffer:draw->buffer offset:draw->offset atIndex:0];
        [enc setVertexBytes:&u length:sizeof(u) atIndex:1];
        if (draw->texture != nil) {
            [enc setFragmentTexture:draw->texture atIndex:0];
            [enc setFragmentSamplerState:draw->sampler atIndex:0];
        }
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:draw->num_vertices];
    }
    draw_tree_shadows(enc, fx->shadow);
    [enc endEncoding];
    id<MTLBlitCommandEncoder> blit = [mtl.command_buffer blitCommandEncoder];
    [blit generateMipmapsForTexture:mtl.shadow_map];
    [blit endEncoding];
}

static void draw_footprints(const struct EffectUniforms *fx) {
    MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = mtl.scene_color;
    pass.colorAttachments[0].loadAction = MTLLoadActionLoad;
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    id<MTLRenderCommandEncoder> enc = [mtl.command_buffer renderCommandEncoderWithDescriptor:pass];
    id<MTLBuffer> buffer;
    size_t offset, size = gSceneEffects.num_prints * sizeof(struct ScenePrint);
    memcpy(allocate_vertices(size, &buffer, &offset), gSceneEffects.prints, size);
    [enc setRenderPipelineState:mtl.print_pipeline];
    // The far sides of the boxes, as the camera can be inside of one
    [enc setFrontFacingWinding:MTLWindingCounterClockwise];
    [enc setCullMode:MTLCullModeFront];
    [enc setVertexBuffer:buffer offset:offset atIndex:0];
    [enc setFragmentBuffer:buffer offset:offset atIndex:0];
    [enc setVertexBytes:fx length:sizeof(*fx) atIndex:1];
    [enc setFragmentBytes:fx length:sizeof(*fx) atIndex:1];
    [enc setFragmentTexture:mtl.scene_depth atIndex:0];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:36 instanceCount:gSceneEffects.num_prints];
    [enc endEncoding];
}

// Finishes the 3D scene and copies it to the window with the effects
static void gfx_metal_scene_end(void) {
    if (mtl.encoder == nil || !mtl.in_scene) {
        return;
    }
    @autoreleasepool {
        const struct SceneEffects *scene = &gSceneEffects;
        if (scene->valid && scene->particles.visible && mtl.encoder != nil) {
            draw_particles();
        }
        struct EffectUniforms fx = { .near = 1.0f, .far = 2.0f, .tan_half_fov = 1.0f };

        end_scene_pass(MTLStoreActionMultisampleResolve);
        mtl.in_scene = false;
        fx.light[0] = fx.light[1] = fx.light[2] = fx.light[3] = 1.0f;

        if (scene->valid) {
            fx.near = scene->near;
            fx.far = scene->far;
            fx.tan_half_fov = scene->tan_half_fov;
            fx.aspect = (float) mtl.scene_color.width / mtl.scene_color.height;
            for (int i = 0; i < 3; i++) {
                fx.haze[i] = scene->haze_color[i] * storm_dims(scene->haze_color);
            }
            fx.haze[3] = configHaze ? scene->haze_density : 0.0f;
            fx.wetness = scene->wetness;
            fx.occlusion = configAmbientOcclusion;
            fx.bloom = configBloom;
            fx.color = configRealisticColor;
            for (int i = 0; i < 3; i++) {
                for (int j = 0; j < 3; j++) {
                    fx.axes[i][j] = j == 2 ? -scene->axes[i][j] : scene->axes[i][j];
                }
                fx.camera[i] = scene->camera[i];
            }
            fx.camera[3] = state.time;
            memcpy(fx.light, scene->day.light, sizeof(scene->day.light));
            fx.light[3] = scene->day.shadow;
            memcpy(fx.player, scene->player, sizeof(scene->player));
            memcpy(fx.sun, scene->day.light_from, sizeof(scene->day.light_from));
            fx.sun[3] = scene->day.active;
            memcpy(fx.lean, scene->day.lean, sizeof(scene->day.lean));
            if (configWater && scene->underwater) {
                static const float colors[][4] = { { 0.07f, 0.30f, 0.62f, 1 }, { 0.07f, 0.30f, 0.62f, 1 }, { 0.03f, 0.33f, 0.40f, 1 }, { 0.02f, 0.38f, 0.50f, 1 } };
                memcpy(fx.water, colors[mtl.water], sizeof(fx.water));
                fx.air[0] = scene->particles.water_level;
                fx.air[1] = scene->open_sky && scene->day.night < 0.5f;
                for (int i = 0; i < 3; i++) {
                    fx.water[i] *= fminf(scene->day.light[i], 1.0f);
                }
            }
        }
        if (scene->valid && (mtl.num_caster_draws > 0 || trees_have_shadows())) {
            memcpy(fx.shadow, scene->shadow_center, sizeof(scene->shadow_center));
            fx.shadow[3] = SHADOW_AREA;
            draw_shadow_map(&fx);
        }
        mtl.num_caster_draws = 0;
        state.caster = 0;
        if (scene->valid && scene->num_prints > 0) {
            draw_footprints(&fx);
        }
        if (fx.occlusion) {
            id<MTLTexture> targets[] = { mtl.distances, mtl.rough_occlusion, mtl.occlusion };
            id<MTLRenderPipelineState> pipelines[] = { mtl.distances_pipeline, mtl.occlusion_pipeline, mtl.occlusion_blur_pipeline };
            for (int i = 0; i < 3; i++) {
                id<MTLRenderCommandEncoder> enc = screen_pass(targets[i]);
                [enc setRenderPipelineState:pipelines[i]];
                [enc setFragmentTexture:i < 2 ? mtl.scene_depth : mtl.rough_occlusion atIndex:0];
                if (i == 1) {
                    [enc setFragmentTexture:mtl.distances atIndex:1];
                }
                [enc setFragmentBytes:&fx length:sizeof(fx) atIndex:0];
                [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
                [enc endEncoding];
            }
        }
        if (fx.bloom) {
            id<MTLRenderCommandEncoder> enc = screen_pass(mtl.bloom_source);
            [enc setRenderPipelineState:mtl.bloom_pipeline];
            [enc setFragmentTexture:mtl.scene_color atIndex:0];
            [enc setFragmentTexture:mtl.scene_depth atIndex:1];
            [enc setFragmentBytes:&fx length:sizeof(fx) atIndex:0];
            [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
            [enc endEncoding];
            [mtl.blur encodeToCommandBuffer:mtl.command_buffer sourceTexture:mtl.bloom_source destinationTexture:mtl.bloom];
        }

        MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
        const bool smooth = mtl.hud_color != nil;
        pass.colorAttachments[0].texture = smooth ? mtl.hud_color : mtl.drawable.texture;
        pass.colorAttachments[0].resolveTexture = smooth ? mtl.drawable.texture : nil;
        pass.colorAttachments[0].loadAction = MTLLoadActionDontCare;
        pass.colorAttachments[0].storeAction = smooth ? MTLStoreActionMultisampleResolve : MTLStoreActionStore;
        pass.depthAttachment.texture = mtl.depth_texture;
        pass.depthAttachment.loadAction = MTLLoadActionClear;
        pass.depthAttachment.storeAction = MTLStoreActionDontCare;
        pass.depthAttachment.clearDepth = 1.0;
        bool enlarge = mtl.composed != nil;
        mtl.encoder = enlarge ? screen_pass(mtl.composed) : [mtl.command_buffer renderCommandEncoderWithDescriptor:pass];
        [mtl.encoder setRenderPipelineState:enlarge ? mtl.compose_pipeline : mtl.final_pipelines[smooth]];
        [mtl.encoder setFragmentBytes:&fx length:sizeof(fx) atIndex:0];
        [mtl.encoder setFragmentTexture:mtl.scene_color atIndex:0];
        [mtl.encoder setFragmentTexture:mtl.scene_depth atIndex:1];
        [mtl.encoder setFragmentTexture:mtl.occlusion atIndex:2];
        [mtl.encoder setFragmentTexture:mtl.bloom atIndex:3];
        [mtl.encoder setFragmentTexture:mtl.shadow_map atIndex:4];
        [mtl.encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        draw_lamps(!enlarge, smooth);
        if (enlarge) {
            [mtl.encoder endEncoding];
            if (@available(macOS 13.0, *)) {
                [mtl.scaler encodeToCommandBuffer:mtl.command_buffer];
            }
            mtl.encoder = [mtl.command_buffer renderCommandEncoderWithDescriptor:pass];
            [mtl.encoder setRenderPipelineState:mtl.copy_pipelines[smooth]];
            [mtl.encoder setFragmentTexture:mtl.enlarged atIndex:0];
            [mtl.encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        }

        // The HUD continues on the same pass
        mtl.pass_sample_shift = smooth ? HUD_SAMPLE_SHIFT : 0;
        memset(&applied, 0, sizeof(applied));
    }
}

static void gfx_metal_init(void) {
    @autoreleasepool {
        mtl.device = MTLCreateSystemDefaultDevice();
        if (mtl.device == nil || ![mtl.device supportsFamily:MTLGPUFamilyApple7]) {
            fprintf(stderr, "Metal: an Apple silicon GPU is required\n");
            exit(1);
        }
        mtl.queue = [mtl.device newCommandQueue];

        mtl.layer = (__bridge CAMetalLayer *) gfx_sdl_get_metal_layer();
        mtl.layer.device = mtl.device;
        mtl.layer.pixelFormat = COLOR_FORMAT;
        mtl.layer.framebufferOnly = YES;
        mtl.layer.opaque = YES;
        mtl.layer.maximumDrawableCount = 3;

        for (int test = 0; test < 2; test++) {
            for (int write = 0; write < 2; write++) {
                MTLDepthStencilDescriptor *desc = [MTLDepthStencilDescriptor new];
                desc.depthCompareFunction = test ? MTLCompareFunctionLessEqual : MTLCompareFunctionAlways;
                desc.depthWriteEnabled = write;
                mtl.depth_states[test][write] = [mtl.device newDepthStencilStateWithDescriptor:desc];
            }
        }

        textures = [NSMutableArray array];
        init_effects();
        init_grass();
        init_railings();
        init_trees();
        init_particles();
        init_sky();
        init_lamps();
        hd_textures_init(mtl.device, mtl.queue);
        mtl.frame_semaphore = dispatch_semaphore_create(FRAMES_IN_FLIGHT);
        for (int i = 0; i < FRAMES_IN_FLIGHT; i++) {
            mtl.vertex_chunks[i] = [NSMutableArray array];
        }
    }
}

static void gfx_metal_on_resize(void) {
}

static void gfx_metal_start_frame(void) {
    state.frame_count++;
    state.time = fmod(state.time + 1.0 / (30 * gFramesPerUpdate), 3600.0);
    state.blown = state.time < 0.1 ? 0.0 : state.blown + gSceneEffects.wind / (30 * gFramesPerUpdate);

    @autoreleasepool {
        static unsigned int filter = ~0u;
        if (filter != configFilter) {
            filter = configFilter;
            make_samplers(filter);
        }
        hd_textures_poll();
        // A minimized window has no drawables, and asking for one blocks for up to a second
        mtl.drawable = gfx_sdl_is_minimized() ? nil : [mtl.layer nextDrawable];
        if (mtl.drawable == nil) {
            return; // Nothing is drawn, but the game goes on
        }

        dispatch_semaphore_wait(mtl.frame_semaphore, DISPATCH_TIME_FOREVER);
        mtl.frame_index = (mtl.frame_index + 1) % FRAMES_IN_FLIGHT;
        mtl.chunk_index = 0;
        mtl.chunk_pos = 0;

        id<MTLTexture> target = mtl.drawable.texture;
        update_targets(target);

        mtl.in_scene = true;
        mtl.num_caster_draws = 0;
        state.caster = 0;
        mtl.pass_sample_shift = mtl.sample_shift;
        mtl.command_buffer = [mtl.queue commandBuffer];
        begin_scene_pass(MTLLoadActionClear);
    }
}

static void gfx_metal_end_frame(void) {
    gfx_metal_scene_end(); // Unless the game already did, before the HUD
    if (mtl.encoder == nil) {
        return;
    }
    @autoreleasepool {
        [mtl.encoder endEncoding];
        dispatch_semaphore_t semaphore = mtl.frame_semaphore;
        [mtl.command_buffer addCompletedHandler:^(id<MTLCommandBuffer> buffer) {
            if (buffer.status == MTLCommandBufferStatusError) {
                fprintf(stderr, "Metal: frame failed: %s\n", buffer.error.localizedDescription.UTF8String);
            }
            last_gpu_time = buffer.GPUEndTime - buffer.GPUStartTime;
            dispatch_semaphore_signal(semaphore);
        }];
        // Let the GPU start now. The frame is presented in finish_render, after waiting for its turn.
        [mtl.command_buffer commit];
        mtl.encoder = nil;
        mtl.command_buffer = nil;
    }
}

static void gfx_metal_finish_render(void) {
    if (mtl.drawable == nil) {
        return;
    }
    @autoreleasepool {
        id<MTLCommandBuffer> present = [mtl.queue commandBuffer];
        [present presentDrawable:mtl.drawable];
        [present commit];
        mtl.drawable = nil;
    }
}

static bool gfx_metal_seam_color(uint32_t texture_id, float color[3]) {
    GfxMetalTexture *t = textures[texture_id];
    // Photos of ground, rock and walls. Not roofs, wood, marble or images, which end where something else begins.
    if (t.material == nil || t.material->mode > 2 || t.material->parts[0].mapping == 0 || t.material->parts[0].gloss > 0.0f) {
        return false;
    }
    memcpy(color, t->average, sizeof(t->average));
    return true;
}

struct GfxRenderingAPI gfx_metal_api = {
    gfx_metal_z_is_from_0_to_1,
    gfx_metal_unload_shader,
    gfx_metal_load_shader,
    gfx_metal_create_and_load_new_shader,
    gfx_metal_lookup_shader,
    gfx_metal_shader_get_info,
    gfx_metal_new_texture,
    gfx_metal_select_texture,
    gfx_metal_upload_texture,
    gfx_metal_set_sampler_parameters,
    gfx_metal_set_depth_test,
    gfx_metal_set_depth_mask,
    gfx_metal_set_zmode_decal,
    gfx_metal_set_viewport,
    gfx_metal_set_scissor,
    gfx_metal_set_use_alpha,
    gfx_metal_draw_triangles,
    gfx_metal_init,
    gfx_metal_on_resize,
    gfx_metal_start_frame,
    gfx_metal_end_frame,
    gfx_metal_finish_render,
    gfx_metal_set_texture_source,
    gfx_metal_texture_reload_needed,
    gfx_metal_scene_end,
    gfx_metal_fade_begin,
    gfx_metal_fade_end,
    gfx_metal_set_caster,
    gfx_metal_set_player,
    gfx_metal_draw_tree,
    gfx_metal_draw_sky,
    gfx_metal_seam_color,
    true
};

#endif
