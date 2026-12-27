// What shines at night: the windows of the castle, with their light on the walls, and fireflies. Included in gfx_metal.m.
// It is added to the finished picture, because the night has darkened the scene by then.

struct LampUniforms {
    float near, far, tan_half_fov, aspect;
    float axes[3][4], camera[4]; // How visible lamps are in the last one
};
struct Lamp {
    float position[3], reach;
    float facing[3], half_width;
    float half_height, strength, kind, unused; // Kind: 0 = window, 1 = firefly
};
#define MAX_FIREFLIES 180
#define FIREFLY_SPACING 390.0f

static NSString *const lamp_source = @R"MSL(
struct Lamps {
    float near, far, tan_half_fov, aspect;
    float4 axes[3], camera;
};
struct Lamp {
    packed_float3 position;
    float reach;
    packed_float3 facing;
    float half_width, half_height, strength, kind, unused;
};
struct LampVaryings {
    float4 position [[position]];
    float2 at;
    float z [[flat]];
    uint index [[flat]];
};
vertex LampVaryings lamp_vertex(uint id [[vertex_id]], uint index [[instance_id]], const device Lamp *lamps [[buffer(0)]], constant Lamps &g [[buffer(1)]]) {
    Lamp lamp = lamps[index];
    float2 corner = float2(id & 1 ? 1.0 : -1.0, id & 2 ? 1.0 : -1.0);
    float3 d = float3(lamp.position) - g.camera.xyz, v = d.x * g.axes[0].xyz + d.y * g.axes[1].xyz + d.z * g.axes[2].xyz;
    LampVaryings out;
    out.at = corner;
    out.z = v.z;
    out.index = index;
    float r = lamp.reach;
    if (lamp.kind < 0.5 && length(d) < r * 1.5) {
        out.position = float4(corner, 0.5, 1.0); // The camera is in its light
    } else if (v.z < (lamp.kind < 0.5 ? r * 0.5 : 20.0)) {
        out.position = float4(2.0, 2.0, 0.5, 1.0); // Behind the camera
    } else {
        // A bit larger, as spheres are seen from closer than their middle
        float2 size = r * (lamp.kind < 0.5 ? 1.35 : 1.0) / v.z / float2(g.tan_half_fov * g.aspect, g.tan_half_fov);
        out.position = float4(v.xy / v.z / float2(g.tan_half_fov * g.aspect, g.tan_half_fov) + corner * size, 0.5, 1.0);
    }
    return out;
}

fragment float4 lamp_fragment(LampVaryings in [[stage_in]], const device Lamp *lamps [[buffer(0)]], constant Lamps &g [[buffer(1)]],
                              texture2d<float> scene [[texture(0)]], depth2d<float> depth [[texture(1)]]) {
    Lamp lamp = lamps[in.index];
    uint2 pixel = uint2(in.position.xy);
    float raw = depth.read(pixel), z = g.near * g.far / (g.far - raw * (g.far - g.near));
    if (lamp.kind > 0.5) {
        float r = length(in.at), glow = 0.38 * pow(saturate(1.0 - r), 3.0) + smoothstep(0.17, 0.06, r);
        glow *= lamp.strength * smoothstep(-6.0, 14.0, z - in.z);
        return float4(float3(0.80, 1.0, 0.30) * glow, 0.0);
    }
    if (raw >= 1.0) {
        return float4(0.0);
    }
    float2 size = float2(depth.get_width(), depth.get_height()), ndc = (float2(pixel) + 0.5) / size * float2(2.0, -2.0) + float2(-1.0, 1.0);
    float3 v = float3(ndc.x * g.aspect * g.tan_half_fov, ndc.y * g.tan_half_fov, 1.0) * z;
    float3 p = g.camera.xyz + float3(dot(v, g.axes[0].xyz), dot(v, g.axes[1].xyz), dot(v, g.axes[2].xyz)) - float3(lamp.position);
    float3 facing = float3(lamp.facing), c = scene.read(pixel).rgb;
    float across = dot(p, float3(facing.z, 0.0, -facing.x)), out = dot(p, facing);
    float2 q = float2(across / lamp.half_width, p.y / lamp.half_height);
    float3 warm = float3(1.0, 0.66, 0.26);
    // The window itself
    float inside = smoothstep(1.02, 0.86, length(q * float2(1.0, 1.0))) * smoothstep(40.0, 20.0, abs(out));
    float3 light = 0.0;
    if (inside > 0.0) {
        bool princess = lamp.half_width > 300.0;
        light += inside * (princess ? c * float3(0.85, 0.66, 0.42) + 0.10 * warm : (c * 1.25 + 0.28) * warm);
    }
    // And what is around it
    float far = length(float3(max(abs(across) - lamp.half_width * 0.7, 0.0), max(abs(p.y) - lamp.half_height * 0.7, 0.0), out));
    float near = saturate(1.0 - far / (lamp.reach * 0.85));
    light += c * warm * 0.75 * near * near * smoothstep(-60.0, -10.0, out) * (1.0 - inside);
    return float4(light * lamp.strength, 0.0);
}
)MSL";

static struct {
    id<MTLRenderPipelineState> pipelines[3]; // Without a depth buffer, on the window, and there with several samples
} lamps;

static void init_lamps(void) {
    NSError *error = nil;
    id<MTLLibrary> library = [mtl.device newLibraryWithSource:[NSString stringWithFormat:@"#include <metal_stdlib>\nusing namespace metal;\n%@", lamp_source] options:nil error:&error];
    if (library == nil) {
        fatal("shader compilation failed", error);
    }
    for (int window = 0; window < 3; window++) {
        MTLRenderPipelineDescriptor *desc = [MTLRenderPipelineDescriptor new];
        desc.label = @"lamps";
        desc.vertexFunction = [library newFunctionWithName:@"lamp_vertex"];
        desc.fragmentFunction = [library newFunctionWithName:@"lamp_fragment"];
        desc.colorAttachments[0].pixelFormat = COLOR_FORMAT;
        desc.colorAttachments[0].writeMask = MTLColorWriteMaskRed | MTLColorWriteMaskGreen | MTLColorWriteMaskBlue;
        desc.colorAttachments[0].blendingEnabled = YES;
        desc.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorOne;
        desc.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceColor; // Never gets too bright
        desc.depthAttachmentPixelFormat = window ? DEPTH_FORMAT : MTLPixelFormatInvalid;
        desc.rasterSampleCount = window == 2 ? 1 << HUD_SAMPLE_SHIFT : 1;
        lamps.pipelines[window] = [mtl.device newRenderPipelineStateWithDescriptor:desc error:&error];
        if (lamps.pipelines[window] == nil) {
            fatal("pipeline creation failed", error);
        }
    }
}

static float firefly_random(uint32_t *seed) {
    *seed ^= *seed << 13, *seed ^= *seed >> 17, *seed ^= *seed << 5;
    return (*seed >> 8) / 16777216.0f;
}

// Each one stays around a place of its own above the ground
static int add_fireflies(struct Lamp *list, float visible) {
    const struct SceneEffects *scene = &gSceneEffects;
    const struct SceneParticles *air = &scene->particles;
    const float time = air->time - (air->halfway ? air->seconds_per_update * 0.5f : 0.0f), reach = 1500.0f;
    int count = 0, x0 = (int) floorf((scene->camera[0] - reach) / FIREFLY_SPACING), z0 = (int) floorf((scene->camera[2] - reach) / FIREFLY_SPACING);
    int number = (int) (2.0f * reach / FIREFLY_SPACING) + 1;

    for (int z = z0; z <= z0 + number; z++) {
        for (int x = x0; x <= x0 + number && count < MAX_FIREFLIES; x++) {
            uint32_t seed = (uint32_t) x * 73856093u ^ (uint32_t) z * 19349663u ^ 0x5bd1e995u;
            for (int i = 0; i < 4; i++) {
                firefly_random(&seed);
            }
            float px = (x + firefly_random(&seed)) * FIREFLY_SPACING, pz = (z + firefly_random(&seed)) * FIREFLY_SPACING;
            float up = 45.0f + 130.0f * firefly_random(&seed), phase = 6.28f * firefly_random(&seed), speed = 0.7f + 0.6f * firefly_random(&seed);
            int cx = (int) floorf(px / PARTICLE_CELL_SIZE), cz = (int) floorf(pz / PARTICLE_CELL_SIZE);
            if (cx < air->first_cell[0] || cz < air->first_cell[1] || cx >= air->first_cell[0] + PARTICLE_CELLS || cz >= air->first_cell[1] + PARTICLE_CELLS) {
                continue;
            }
            const struct ParticleCell *cell = &air->cells[cz & (PARTICLE_CELLS - 1)][cx & (PARTICLE_CELLS - 1)];
            if (cell->water > 0.0f || !air->soft[cz & (PARTICLE_CELLS - 1)][cx & (PARTICLE_CELLS - 1)] || cell->height < -19000.0f || fabsf(cell->slope[0]) + fabsf(cell->slope[1]) > 1.2f) {
                continue;
            }
            float t = time * speed + phase, blink = sinf(t * 1.3f) + 0.4f * sinf(t * 2.9f + phase);
            float dx = px - scene->camera[0], dz = pz - scene->camera[2], away = sqrtf(dx * dx + dz * dz);
            float strength = visible * fminf(fmaxf(0.35f + blink, 0.0f), 1.0f) * fminf(fmaxf((reach - away) / 400.0f, 0.0f), 1.0f);
            if (strength <= 0.01f) {
                continue;
            }
            list[count++] = (struct Lamp) {
                .position = { px + 46.0f * sinf(t * 0.61f) + 18.0f * sinf(t * 1.7f), cell->height + up + 22.0f * sinf(t * 0.83f + 1.0f), pz + 46.0f * cosf(t * 0.47f) },
                .reach = 24.0f + 0.012f * away, .strength = strength, .kind = 1.0f,
            };
        }
    }
    return count;
}

// On the same pass as the finished scene
static void draw_lamps(bool window, bool smooth) {
    const struct SceneEffects *scene = &gSceneEffects;
    const struct SceneDay *day = &scene->day;
    if (!scene->valid || !day->active || day->night <= 0.0f) {
        return;
    }
    static struct Lamp list[MAX_SCENE_LAMPS + MAX_FIREFLIES];
    int count = 0;
    float on = fminf(fmaxf((day->night - 0.15f) / 0.5f, 0.0f), 1.0f);
    for (int i = 0; i < day->num_lamps && on > 0.0f; i++) {
        const struct SceneLamp *lamp = &day->lamps[i];
        float toward = 0.0f;
        for (int a = 0; a < 3; a++) {
            toward += (scene->camera[a] - lamp->position[a]) * lamp->facing[a];
        }
        if (toward < 0.0f) {
            continue; // On the other side of the castle
        }
        struct Lamp *l = &list[count++];
        *l = (struct Lamp) { .reach = lamp->half_width * 3.4f, .half_width = lamp->half_width, .half_height = lamp->half_height, .strength = on };
        memcpy(l->position, lamp->position, sizeof(l->position));
        memcpy(l->facing, lamp->facing, sizeof(l->facing));
    }
    float fireflies = fminf(fmaxf((day->night - 0.5f) / 0.5f, 0.0f), 1.0f) * (1.0f - fminf(scene->wetness * 2.0f, 1.0f));
    if (scene->particles.visible && !scene->underwater && fireflies > 0.0f) {
        count += add_fireflies(list + count, fireflies);
    }
    if (count == 0) {
        return;
    }
    struct LampUniforms u = { scene->near, scene->far, scene->tan_half_fov, (float) mtl.scene_color.width / mtl.scene_color.height };
    for (int a = 0; a < 3; a++) {
        for (int b = 0; b < 3; b++) {
            u.axes[a][b] = b == 2 ? -scene->axes[a][b] : scene->axes[a][b];
        }
        u.camera[a] = scene->camera[a];
    }
    id<MTLBuffer> buffer;
    size_t offset;
    memcpy(allocate_vertices(count * sizeof(list[0]), &buffer, &offset), list, count * sizeof(list[0]));
    [mtl.encoder setRenderPipelineState:lamps.pipelines[!window ? 0 : smooth ? 2 : 1]];
    [mtl.encoder setVertexBuffer:buffer offset:offset atIndex:0];
    [mtl.encoder setFragmentBuffer:buffer offset:offset atIndex:0];
    [mtl.encoder setVertexBytes:&u length:sizeof(u) atIndex:1];
    [mtl.encoder setFragmentBytes:&u length:sizeof(u) atIndex:1];
    [mtl.encoder setFragmentTexture:mtl.scene_color atIndex:0];
    [mtl.encoder setFragmentTexture:mtl.scene_depth atIndex:1];
    [mtl.encoder drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4 instanceCount:count];
}
