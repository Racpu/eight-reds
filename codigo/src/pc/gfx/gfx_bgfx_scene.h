// Part of gfx_bgfx.c: the pictures that a frame is made of. The 3D scene is drawn into one of its own, and at the end copied to the
// window with shadows and with what being under water does. The HUD is drawn on top of that.

#define SHADOW_MAP_SIZE 2048
#define SUN_SHADOW_AREA 5600.0f
#define MAX_CASTER_DRAWS 4096
#define MAX_WORLD_SHADOW_DRAWS 2048
#define MAX_HIDDEN_SHADOW_VERTS (16384 * 3)
#define SCREEN_FLAGS (BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_W_CLAMP)
#define POINT_FLAGS (SCREEN_FLAGS | BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT | BGFX_SAMPLER_MIP_POINT)
#define DEPTH_FORMAT BGFX_TEXTURE_FORMAT_D32F
#define SCENE_VECTORS 11 // Of u_scene in shaders/scene.sh

#define WRITE_COLOR (BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A)

struct Target {
    bgfx_frame_buffer_handle_t buffer;
    bgfx_texture_handle_t color, depth;
};

// Triangles that are drawn again for the shadows
struct CasterDraw {
    bgfx_transient_vertex_buffer_t vertices;
    uint32_t count;
    bgfx_texture_handle_t texture; // White unless it has holes
    uint32_t sampler;
    int caster;
};

// Culled/back-facing opaque level vertices retained so off-screen roofs/towers still cast stable sun shadows
struct ShadowVertex {
    float position[4];
    float tex[2];
};

static struct {
    uint32_t width, height;
    int samples;           // For each pixel: 1, 2 or 4
    struct Target scene, copy, composed;
    struct Target coarse, shadow, sun_shadow;
    struct Target marks;   // How footprints change the ground
    struct Target distances, rough_occlusion, occlusion, bloom[2]; // Smaller
    bool started;
    bool behind_copied;    // The copy shows the scene without the water
    int water;             // The kind that was drawn last
    int caster;            // Index in gSceneEffects.casters
    int num_draws;
    struct CasterDraw draws[MAX_CASTER_DRAWS];
    int num_world_draws;
    struct CasterDraw world_draws[MAX_WORLD_SHADOW_DRAWS];
    struct ShadowVertex *hidden_world;
    uint32_t num_hidden_world;
    bgfx_vertex_layout_t shadow_layout;
    float blown;           // The sum of the wind over time. Multiplying them would make everything jump when the wind changes.
    bgfx_vertex_buffer_handle_t triangle;
    bgfx_program_handle_t resolve, resolve_smooth, coarse_program, shadow_program, final, water_program;
    bgfx_uniform_handle_t uniforms, caster_uniform, under, air, water_uniform, pools, shadows, sun_shadows, behind, behind_depth, coarse_depth;
    bgfx_uniform_handle_t effects, marks_texture, occlusion_texture, bloom_texture;
} sScene;

static bgfx_program_handle_t new_program(const bgfx_memory_t *vertex, const bgfx_memory_t *fragment) {
    return bgfx_create_program(bgfx_create_shader(vertex), bgfx_create_shader(fragment), true);
}

static bgfx_uniform_handle_t new_uniform(const char *name, int count) {
    return count > 0 ? bgfx_create_uniform(name, BGFX_UNIFORM_TYPE_VEC4, count) : bgfx_create_uniform(name, BGFX_UNIFORM_TYPE_SAMPLER, 1);
}

static bgfx_texture_handle_t new_target(int width, int height, bool mips, bgfx_texture_format_t format, uint64_t flags) {
    return bgfx_create_texture_2d(width > 0 ? width : 1, height > 0 ? height : 1, mips, 1, format, flags, NULL, 0);
}

// The textures belong to the buffer from then on
static bgfx_frame_buffer_handle_t new_buffer(const struct Target *target, bool mips) {
    bgfx_attachment_t parts[2];
    bgfx_attachment_init(&parts[0], target->color, BGFX_ACCESS_WRITE, 0, 1, 0, mips ? BGFX_ATTACHMENT_AUTO_GEN_MIPS : 0);
    if (BGFX_HANDLE_IS_VALID(target->depth)) {
        bgfx_attachment_init(&parts[1], target->depth, BGFX_ACCESS_WRITE, 0, 1, 0, 0);
    }
    return bgfx_create_frame_buffer_from_attachment(BGFX_HANDLE_IS_VALID(target->depth) ? 2 : 1, parts, true);
}

static void init_scene(enum Renderer renderer) {
    static const float corners[3][4] = { { -1, -1, 0, 1 }, { 3, -1, 0, 1 }, { -1, 3, 0, 1 } };
    static bgfx_vertex_layout_t layout;
    bgfx_vertex_layout_begin(&layout, bgfx_get_renderer_type());
    bgfx_vertex_layout_add(&layout, BGFX_ATTRIB_POSITION, 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
    bgfx_vertex_layout_end(&layout);
    sScene.triangle = bgfx_create_vertex_buffer(bgfx_make_ref(corners, sizeof(corners)), &layout, BGFX_BUFFER_NONE);
    bgfx_vertex_layout_begin(&sScene.shadow_layout, bgfx_get_renderer_type());
    bgfx_vertex_layout_add(&sScene.shadow_layout, BGFX_ATTRIB_POSITION, 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
    bgfx_vertex_layout_add(&sScene.shadow_layout, BGFX_ATTRIB_TEXCOORD0, 2, BGFX_ATTRIB_TYPE_FLOAT, false, false);
    bgfx_vertex_layout_end(&sScene.shadow_layout);

    sScene.resolve = new_program(SHADER(vs_screen), SHADER(fs_resolve));
    sScene.resolve_smooth = new_program(SHADER(vs_screen), SHADER(fs_resolve_smooth));
    sScene.coarse_program = new_program(SHADER(vs_screen), SHADER(fs_coarse));
    sScene.shadow_program = new_program(SHADER(vs_shadow), SHADER(fs_shadow));
    sScene.final = new_program(SHADER(vs_screen), SHADER(fs_final));
    sScene.water_program = new_program(SHADER(vs_water), SHADER(fs_water));
    sScene.uniforms = new_uniform("u_scene", SCENE_VECTORS);
    sScene.caster_uniform = new_uniform("u_caster", 1);
    sScene.under = new_uniform("u_under", 1);
    sScene.air = new_uniform("u_air", 1);
    sScene.water_uniform = new_uniform("u_water", 3);
    sScene.pools = new_uniform("u_pools", NUM_CASTLE_POOLS);
    gCanDrawPuddles = true;
    sScene.effects = new_uniform("u_effects", 5);
    sScene.occlusion_texture = new_uniform("s_occlusion", 0);
    sScene.bloom_texture = new_uniform("s_bloom", 0);
    sScene.marks_texture = new_uniform("s_marks", 0);
    sScene.shadows = new_uniform("s_shadows", 0);
    sScene.sun_shadows = new_uniform("s_sun_shadow", 0);
    sScene.behind = new_uniform("s_behind", 0);
    sScene.behind_depth = new_uniform("s_behind_depth", 0);
    sScene.coarse_depth = new_uniform("s_coarse", 0);

    sScene.shadow.color = new_target(SHADOW_MAP_SIZE, SHADOW_MAP_SIZE, true, BGFX_TEXTURE_FORMAT_RGBA16F, BGFX_TEXTURE_RT | SCREEN_FLAGS);
    sScene.shadow.depth = new_target(SHADOW_MAP_SIZE, SHADOW_MAP_SIZE, false, DEPTH_FORMAT, BGFX_TEXTURE_RT_WRITE_ONLY);
    sScene.shadow.buffer = new_buffer(&sScene.shadow, true);
    sScene.sun_shadow.color = new_target(SHADOW_MAP_SIZE, SHADOW_MAP_SIZE, false, BGFX_TEXTURE_FORMAT_R32F, BGFX_TEXTURE_RT | POINT_FLAGS);
    sScene.sun_shadow.depth = new_target(SHADOW_MAP_SIZE, SHADOW_MAP_SIZE, false, DEPTH_FORMAT, BGFX_TEXTURE_RT_WRITE_ONLY);
    sScene.sun_shadow.buffer = new_buffer(&sScene.sun_shadow, false);
    gCanCastShadows = true;
}

// Without depth
static struct Target new_screen_target(int width, int height, bgfx_texture_format_t format, uint64_t flags) {
    struct Target target = { .color = new_target(width, height, false, format, BGFX_TEXTURE_RT | flags), .depth = BGFX_INVALID_HANDLE };
    target.buffer = new_buffer(&target, false);
    return target;
}

// For copies of the scene: the depth is a color, and there is one sample
static struct Target new_copy_target(void) {
    struct Target target;
    target.color = new_target(sSceneWidth, sSceneHeight, false, BGFX_TEXTURE_FORMAT_RGBA8, BGFX_TEXTURE_RT | SCREEN_FLAGS);
    target.depth = new_target(sSceneWidth, sSceneHeight, false, BGFX_TEXTURE_FORMAT_R32F, BGFX_TEXTURE_RT | POINT_FLAGS);
    target.buffer = new_buffer(&target, false);
    return target;
}

// Those that have the size of the 3D scene
static void update_targets(void) {
    const int samples = configAntialiasing >= 4 ? 4 : configAntialiasing >= 2 ? 2 : 1;
    const bool scaled = sSceneWidth != sWidth || sSceneHeight != sHeight;
    if (sScene.started && sScene.width == sSceneWidth && sScene.height == sSceneHeight && sScene.samples == samples
        && BGFX_HANDLE_IS_VALID(sScene.composed.buffer) == scaled) {
        return;
    }
    if (sScene.started) {
        bgfx_destroy_frame_buffer(sScene.scene.buffer);
        bgfx_destroy_frame_buffer(sScene.copy.buffer);
        if (BGFX_HANDLE_IS_VALID(sScene.composed.buffer)) {
            bgfx_destroy_frame_buffer(sScene.composed.buffer);
        }
        bgfx_destroy_frame_buffer(sScene.coarse.buffer);
        bgfx_destroy_frame_buffer(sScene.marks.buffer);
        bgfx_destroy_frame_buffer(sScene.distances.buffer);
        bgfx_destroy_frame_buffer(sScene.rough_occlusion.buffer);
        bgfx_destroy_frame_buffer(sScene.occlusion.buffer);
        bgfx_destroy_frame_buffer(sScene.bloom[0].buffer);
        bgfx_destroy_frame_buffer(sScene.bloom[1].buffer);
    }
    sScene.started = true;
    sScene.width = sSceneWidth;
    sScene.height = sSceneHeight;
    sScene.samples = samples;
    const uint64_t flags = POINT_FLAGS | (samples == 4 ? BGFX_TEXTURE_RT_MSAA_X4 | BGFX_TEXTURE_MSAA_SAMPLE
                                          : samples == 2 ? BGFX_TEXTURE_RT_MSAA_X2 | BGFX_TEXTURE_MSAA_SAMPLE : BGFX_TEXTURE_RT);
    sScene.scene.color = new_target(sSceneWidth, sSceneHeight, false, BGFX_TEXTURE_FORMAT_RGBA8, flags);
    sScene.scene.depth = new_target(sSceneWidth, sSceneHeight, false, DEPTH_FORMAT, flags);
    sScene.scene.buffer = new_buffer(&sScene.scene, false);
    sScene.copy = new_copy_target();
    if (scaled) {
        sScene.composed = new_screen_target(sSceneWidth, sSceneHeight, BGFX_TEXTURE_FORMAT_RGBA8, SCREEN_FLAGS);
    } else {
        sScene.composed.buffer = (bgfx_frame_buffer_handle_t) BGFX_INVALID_HANDLE;
        sScene.composed.color = sScene.composed.depth = (bgfx_texture_handle_t) BGFX_INVALID_HANDLE;
    }
    sScene.coarse.color = new_target(sSceneWidth / 4, sSceneHeight / 4, false, BGFX_TEXTURE_FORMAT_R32F, BGFX_TEXTURE_RT | POINT_FLAGS);
    sScene.coarse.depth = (bgfx_texture_handle_t) BGFX_INVALID_HANDLE;
    sScene.coarse.buffer = new_buffer(&sScene.coarse, false);
    sScene.marks = new_screen_target(sSceneWidth, sSceneHeight, BGFX_TEXTURE_FORMAT_RGBA16F, POINT_FLAGS);
    sScene.distances = new_screen_target(sSceneWidth / 2, sSceneHeight / 2, BGFX_TEXTURE_FORMAT_R32F, POINT_FLAGS);
    sScene.rough_occlusion = new_screen_target(sSceneWidth / 2, sSceneHeight / 2, BGFX_TEXTURE_FORMAT_RG16F, POINT_FLAGS);
    sScene.occlusion = new_screen_target(sSceneWidth / 2, sSceneHeight / 2, BGFX_TEXTURE_FORMAT_RG16F, POINT_FLAGS);
    for (int i = 0; i < 2; i++) {
        sScene.bloom[i] = new_screen_target(sSceneWidth / 4, sSceneHeight / 4, BGFX_TEXTURE_FORMAT_RGBA8, SCREEN_FLAGS);
    }
}

// Each pass, and each change of the viewport, needs a view of its own. They are drawn in this order.
static void next_view(bgfx_frame_buffer_handle_t buffer, int x, int y, int width, int height, uint16_t clear, uint32_t color) {
    if (sView + 1 < (int) bgfx_get_caps()->limits.maxViews) {
        sView++;
    }
    bgfx_set_view_mode(sView, BGFX_VIEW_MODE_SEQUENTIAL);
    bgfx_set_view_frame_buffer(sView, buffer);
    bgfx_set_view_clear(sView, clear, color, 1.0f, 0);
    bgfx_set_view_rect(sView, x, y, width, height, 0.0f, 1.0f);
}

static const bgfx_frame_buffer_handle_t sWindow = BGFX_INVALID_HANDLE;

static bgfx_frame_buffer_handle_t current_buffer(void) {
    return sInScene ? sScene.scene.buffer : sWindow;
}

// What the shaders in scene.sh want to know. For the next thing that is drawn.
static void set_scene_uniforms(void) {
    const struct SceneEffects *scene = &gSceneEffects;
    float u[SCENE_VECTORS][4] = { { 1.0f, 2.0f, 1.0f, (float) sSceneWidth / sSceneHeight } };

    u[1][3] = sHomogeneousDepth;
    u[2][3] = bgfx_get_caps()->originBottomLeft ? 1.0f : -1.0f;
    u[4][3] = sTime;
    u[8][0] = sSceneWidth;
    u[8][1] = sSceneHeight;
    u[8][2] = sScene.samples;
    u[9][0] = u[9][1] = u[9][2] = 1.0f;
    if (scene->valid) {
        u[0][0] = scene->near;
        u[0][1] = scene->far;
        u[0][2] = scene->tan_half_fov;
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++) {
                u[1 + i][j] = j == 2 ? -scene->axes[i][j] : scene->axes[i][j];
            }
            u[4][i] = scene->camera[i];
            u[5][i] = scene->day.light_from[i];
            u[7][i] = scene->shadow_center[i];
            u[9][i] = scene->day.light[i];
            u[10][i] = scene->player[i];
        }
        u[3][3] = 2.0f * scene->tan_half_fov / sSceneHeight;
        u[5][3] = scene->open_sky ? scene->wetness : 0.0f;
        u[6][0] = scene->day.lean[0];
        u[6][1] = scene->day.lean[1];
        u[6][2] = sScene.blown;
        u[6][3] = scene->wind;
        u[7][3] = SHADOW_AREA;
        u[8][3] = scene->open_sky;
        u[9][3] = scene->day.shadow;
    }
    bgfx_set_uniform(sScene.uniforms, u, SCENE_VECTORS);
}

static void draw_screen(bgfx_program_handle_t program, uint64_t state) {
    bgfx_set_state(state, 0);
    bgfx_set_vertex_buffer(0, sScene.triangle, 0, 3);
    bgfx_submit(sView, program, 0, BGFX_DISCARD_ALL);
}

static void copy_scene_to(const struct Target *target) {
    next_view(target->buffer, 0, 0, sSceneWidth, sSceneHeight, BGFX_CLEAR_NONE, 0);
    set_scene_uniforms();
    bgfx_set_texture(0, sTexUniforms[0], sScene.scene.color, POINT_FLAGS);
    bgfx_set_texture(1, sTexUniforms[1], sScene.scene.depth, POINT_FLAGS);
    draw_screen(sScene.samples > 1 ? sScene.resolve_smooth : sScene.resolve, WRITE_COLOR);
    sViewportChanged = true;
}

// Afterwards other passes can read it
static void copy_scene(void) {
    copy_scene_to(&sScene.copy);
}

/* Water */

// What water mirrors where there is nothing else
static void mirrored_sky(float sky[3]) {
    const struct SceneEffects *scene = &gSceneEffects;
    for (int i = 0; i < 3; i++) {
        sky[i] = scene->haze_color[i];
    }
    if (scene->open_sky) {
        // Bluer than the haze, unless it rains
        const float blue[3] = { 0.42f, 0.66f, 0.95f };
        const float brightness = scene->haze_color[1];
        for (int i = 0; i < 3; i++) {
            sky[i] += (blue[i] * brightness * 1.1f - sky[i]) * 0.55f * (1.0f - scene->wetness);
        }
    }
    for (int i = 0; i < 3; i++) {
        if (gCanDrawClouds) {
            sky[i] *= 1.0f - 0.38f * scene->clouds * (scene->snow > 0.0f ? 0.4f : 1.0f); // Mirrors the clouds
        }
        if (scene->day.active) {
            float own = 0.55f * scene->haze_color[i] + 0.45f * scene->day.top[i];
            sky[i] += (own / fmaxf(scene->day.light[i], 0.1f) - sky[i]) * scene->day.own_haze;
            sky[i] = fminf(sky[i], 1.0f);
        }
    }
}

// Where rain collects outside the castle, for shaders/puddles.sh
static void set_pools(void) {
    static const float pools[NUM_CASTLE_POOLS][3] = { CASTLE_POOLS };
    float u[NUM_CASTLE_POOLS][4] = { { 0 } };
    for (int i = 0; i < NUM_CASTLE_POOLS; i++) {
        memcpy(u[i], pools[i], sizeof(pools[i]));
    }
    bgfx_set_uniform(sScene.pools, u, NUM_CASTLE_POOLS);
}

// Water needs to read what is behind it, so before the first one the scene is copied
static void copy_behind_water(void) {
    if (sScene.behind_copied) {
        return;
    }
    copy_scene();
    next_view(sScene.coarse.buffer, 0, 0, sSceneWidth / 4, sSceneHeight / 4, BGFX_CLEAR_NONE, 0);
    bgfx_set_texture(0, sTexUniforms[0], sScene.copy.depth, POINT_FLAGS);
    draw_screen(sScene.coarse_program, WRITE_COLOR);
    sScene.behind_copied = true;
}

// The last value of the color is which version of the image to take it from instead, if any
static void set_water(const float average[4]) {
    float u[3][4] = { { average[0], average[1], average[2], sProgram->cc.opt_fog } };
    mirrored_sky(u[1]);
    u[2][0] = sProgram->cc.num_inputs > 0;
    u[2][1] = average[3];
    bgfx_set_uniform(sScene.water_uniform, u, 3);
    set_scene_uniforms();
    bgfx_set_texture(2, sScene.behind, sScene.copy.color, SCREEN_FLAGS);
    bgfx_set_texture(3, sScene.behind_depth, sScene.copy.depth, POINT_FLAGS);
    bgfx_set_texture(4, sScene.coarse_depth, sScene.coarse.color, POINT_FLAGS);
}

/* Shadows */

static void draw_tree_shadows(void);
static bool trees_have_shadows(void);
static void draw_wildlife_shadows(void);
static bool wildlife_has_shadows(void);
static void draw_lamps(const struct Target *from);
static bool draw_footprints(const struct Target *from);
static bool draw_occlusion(const struct Target *from);
static bool draw_bloom(const struct Target *from);
static void draw_particles(void);
static void draw_wildlife(void);
static void draw_wildlife_fish(void);
static void draw_castle_portal(void);
static void capture_castle_portal(const struct Target *from);

static void gfx_bgfx_set_caster(int index) {
    sScene.caster = sInScene && index < gSceneEffects.num_casters ? index : 0;
}

// Remembers what was just drawn, if it belongs to a caster
static void keep_for_shadow(const bgfx_transient_vertex_buffer_t *vertices, uint32_t count, const struct Texture *texture) {
    if (sScene.caster == 0 || !sInScene || !gSceneEffects.valid || !sDepthTest || sScene.num_draws == MAX_CASTER_DRAWS) {
        return;
    }
    struct CasterDraw *draw = &sScene.draws[sScene.num_draws++];
    *draw = (struct CasterDraw) { *vertices, count, sTextures[0].handle, 0, sScene.caster };
    if (sProgram->cc.used_textures[0] && sProgram->cc.opt_alpha) {
        const bool replaced = texture->image != NULL && hd_image_ready(texture->image);
        draw->texture = replaced ? texture->image->handle : texture->handle;
        draw->sampler = texture->sampler;
    }
}

// Remembers opaque outdoor level geometry for directional Sun Shadow Mapping
static void keep_for_sun_shadow(const bgfx_transient_vertex_buffer_t *vertices, uint32_t count, const struct Texture *texture) {
    if (sScene.caster != 0 || !sInScene || !gSceneEffects.valid || !gSceneEffects.open_sky || !configShadows
        || !sDepthTest || !sDepthMask || sScene.num_world_draws == MAX_WORLD_SHADOW_DRAWS) {
        return;
    }
    struct CasterDraw *draw = &sScene.world_draws[sScene.num_world_draws++];
    *draw = (struct CasterDraw) { *vertices, count, sTextures[0].handle, 0, 0 };
    if (sProgram->cc.used_textures[0] && sProgram->cc.opt_alpha) {
        const bool replaced = texture->image != NULL && hd_image_ready(texture->image);
        draw->texture = replaced ? texture->image->handle : texture->handle;
        draw->sampler = texture->sampler;
    }
}

// Records culled/back-facing opaque level triangles so off-screen roofs, towers, and arches never stop casting sun shadows
static void gfx_bgfx_add_world_shadow(const float vertices[12]) {
    if (sScene.caster != 0 || !sInScene || !gSceneEffects.valid || !gSceneEffects.open_sky || !configShadows
        || sScene.num_hidden_world + 3 > MAX_HIDDEN_SHADOW_VERTS) {
        return;
    }
    if (sScene.hidden_world == NULL) {
        sScene.hidden_world = malloc(MAX_HIDDEN_SHADOW_VERTS * sizeof(*sScene.hidden_world));
        if (sScene.hidden_world == NULL) {
            return;
        }
    }
    for (int i = 0; i < 3; i++) {
        struct ShadowVertex *v = &sScene.hidden_world[sScene.num_hidden_world++];
        memcpy(v->position, vertices + 4 * i, sizeof(v->position));
        v->tex[0] = 0.0f;
        v->tex[1] = 0.0f;
    }
}

// Directional Sun Shadow Map of the outdoor level geometry (Peach's Castle, bridges, towers, cliffs)
static bool draw_sun_shadow_map(void) {
    if (!gSceneEffects.valid || !gSceneEffects.open_sky || !configShadows
        || (sScene.num_world_draws == 0 && sScene.num_hidden_world == 0)) {
        return false;
    }
    const float u[4] = { SUN_SHADOW_AREA, 0.0f, 0.0f, 1.0f };
    next_view(sScene.sun_shadow.buffer, 0, 0, SHADOW_MAP_SIZE, SHADOW_MAP_SIZE, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0);
    for (int i = 0; i < sScene.num_world_draws; i++) {
        const struct CasterDraw *draw = &sScene.world_draws[i];
        set_scene_uniforms();
        bgfx_set_uniform(sScene.caster_uniform, u, 1);
        bgfx_set_texture(0, sTexUniforms[0], draw->texture, draw->sampler);
        bgfx_set_state(WRITE_COLOR | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS, 0);
        bgfx_set_transient_vertex_buffer(0, &draw->vertices, 0, draw->count);
        bgfx_submit(sView, sScene.shadow_program, 0, BGFX_DISCARD_ALL);
    }
    for (uint32_t off = 0; off < sScene.num_hidden_world; ) {
        uint32_t avail = bgfx_get_avail_transient_vertex_buffer(sScene.num_hidden_world - off, &sScene.shadow_layout);
        uint32_t batch = (avail / 3) * 3;
        if (batch == 0) {
            break;
        }
        bgfx_transient_vertex_buffer_t tvb;
        bgfx_alloc_transient_vertex_buffer(&tvb, batch, &sScene.shadow_layout);
        memcpy(tvb.data, sScene.hidden_world + off, (size_t) batch * sizeof(*sScene.hidden_world));
        set_scene_uniforms();
        bgfx_set_uniform(sScene.caster_uniform, u, 1);
        bgfx_set_texture(0, sTexUniforms[0], sTextures[0].handle, 0);
        bgfx_set_state(WRITE_COLOR | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS, 0);
        bgfx_set_transient_vertex_buffer(0, &tvb, 0, batch);
        bgfx_submit(sView, sScene.shadow_program, 0, BGFX_DISCARD_ALL);
        off += batch;
    }
    bgfx_touch(sView);
    return true;
}

// Returns whether there is any
static bool draw_shadow_map(void) {
    if (!gSceneEffects.valid || (sScene.num_draws == 0 && !trees_have_shadows() && !wildlife_has_shadows())) {
        return false;
    }
    next_view(sScene.shadow.buffer, 0, 0, SHADOW_MAP_SIZE, SHADOW_MAP_SIZE, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0);
    for (int i = 0; i < sScene.num_draws; i++) {
        const struct CasterDraw *draw = &sScene.draws[i];
        const struct SceneCaster *caster = &gSceneEffects.casters[draw->caster];
        const float u[4] = { caster->floor, caster->base, caster->opacity, 0.0f };
        set_scene_uniforms();
        bgfx_set_uniform(sScene.caster_uniform, u, 1);
        bgfx_set_texture(0, sTexUniforms[0], draw->texture, draw->sampler);
        bgfx_set_state(WRITE_COLOR | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS, 0);
        bgfx_set_transient_vertex_buffer(0, &draw->vertices, 0, draw->count);
        bgfx_submit(sView, sScene.shadow_program, 0, BGFX_DISCARD_ALL);
    }
    draw_tree_shadows();
    draw_wildlife_shadows();
    bgfx_touch(sView);
    return true;
}

/* The end of the scene */

static void draw_water_bombs(void);

// What comes after this is the HUD
static void gfx_bgfx_scene_end(void) {
    const struct SceneEffects *scene = &gSceneEffects;
    float under[4] = { 0 }, air[4] = { 0, 0, SHADOW_MAP_SIZE, 0 }, effects[5][4] = { { 0 } };

    if (!sInScene) {
        return;
    }
    draw_castle_portal();
    draw_wildlife();
    draw_wildlife_fish();
    draw_water_bombs();
    if (scene->valid && scene->particles.visible) {
        draw_particles();
    }
    const bool shadows = draw_shadow_map();
    const bool sun_shadows = draw_sun_shadow_map();
    if (sScene.samples > 1) {
        copy_scene();
    }
    if (scene->valid && configWater && scene->underwater) {
        static const float colors[4][4] = { { 0.07f, 0.30f, 0.62f, 1 }, { 0.07f, 0.30f, 0.62f, 1 }, { 0.03f, 0.33f, 0.40f, 1 }, { 0.02f, 0.38f, 0.50f, 1 } };
        memcpy(under, colors[sScene.water], sizeof(under));
        for (int i = 0; i < 3; i++) {
            under[i] *= fminf(scene->day.light[i], 1.0f);
        }
        air[0] = scene->particles.water_level;
        air[1] = scene->open_sky && scene->day.night < 0.5f && scene->clouds < 0.75f;
    }
    air[3] = (shadows ? 1.0f : 0.0f) + (sun_shadows ? 2.0f : 0.0f);
    const struct Target *from = sScene.samples > 1 ? &sScene.copy : &sScene.scene;
    capture_castle_portal(from);
    effects[0][0] = draw_footprints(from);
    if (scene->valid) {
        for (int i = 0; i < 3; i++) {
            effects[1][i] = scene->haze_color[i] * storm_dims(scene->haze_color);
        }
        effects[1][3] = configHaze ? scene->haze_density : 0.0f;
        effects[0][1] = draw_occlusion(from);
        effects[0][2] = draw_bloom(from);
        // Smooth camera-like eye-adaptation exposure when transitioning between dark interiors and bright outdoor sun
        {
            static float sExposure = 1.0f;
            static bool sWasOpenSky = true;
            const bool bright_out = scene->open_sky && scene->day.night < 0.35f && scene->wetness < 0.45f;
            if (bright_out && !sWasOpenSky) {
                sExposure = 0.87f; // Brief sunlit adaptation swell when stepping outdoors
            }
            sWasOpenSky = bright_out;
            const float target = bright_out ? 1.00f : (scene->open_sky ? 1.04f : 1.08f);
            sExposure += (target - sExposure) * 0.032f;
            effects[0][3] = configRealisticColor ? sExposure : 0.0f;
        }
        effects[2][0] = configBloom && !scene->underwater ? scene->god_rays : 0.0f;
        effects[2][1] = (configHaze || configBloom) && !scene->underwater ? scene->heat_haze : 0.0f;
        effects[2][2] = scene->dof_strength;
        effects[2][3] = scene->dof_focus;
        if (configBloom && !scene->underwater && scene->castle_sun[3] > 0.0f) {
            memcpy(effects[3], scene->castle_sun, sizeof(effects[3]));
        } else if (scene->open_sky && scene->day.active) {
            // Outdoors, match sky.sh's exact visible Sun disc direction (including skybox horizon beside() shift at sunset/dawn)
            float sx = scene->day.sun[0], sy = scene->day.sun[1], sz = scene->day.sun[2];
            float t_low = fminf(fmaxf((sy - 0.30f) / 0.25f, 0.0f), 1.0f);
            float low = 1.0f - (t_low * t_low * (3.0f - 2.0f * t_low));
            if (low > 0.001f && scene->tan_half_fov > 0.01f) {
                float ax[3] = { scene->axes[0][0], scene->axes[0][1], -scene->axes[0][2] };
                float ay[3] = { scene->axes[1][0], scene->axes[1][1], -scene->axes[1][2] };
                float az[3] = { scene->axes[2][0], scene->axes[2][1], -scene->axes[2][2] };
                float vx = sx * ax[0] + sy * ay[0] + sz * az[0];
                float vy = sx * ax[1] + sy * ay[1] + sz * az[1];
                float vz = sx * ax[2] + sy * ay[2] + sz * az[2];
                if (vz > 0.08f) {
                    float pitch = asinf(fminf(fmaxf(-scene->axes[1][2], -1.0f), 1.0f)) * 57.29578f;
                    float center = (fminf(fmaxf(4.0f * pitch + 600.0f, 240.0f), 960.0f) - 600.0f) / 120.0f;
                    float len_xz = sqrtf(sx * sx + sz * sz);
                    float at_y_true = vy / (vz * scene->tan_half_fov);
                    float at_y_sky = sy / (fmaxf(len_xz, 0.01f) * scene->tan_half_fov) - center;
                    float v_x = vx / vz;
                    float v_y = (at_y_true + (at_y_sky - at_y_true) * low) * scene->tan_half_fov;
                    float rx = v_x * ax[0] + v_y * ax[1] + ax[2];
                    float ry = v_x * ay[0] + v_y * ay[1] + ay[2];
                    float rz = v_x * az[0] + v_y * az[1] + az[2];
                    float rlen = sqrtf(rx * rx + ry * ry + rz * rz);
                    if (rlen > 0.001f) {
                        sx = rx / rlen;
                        sy = ry / rlen;
                        sz = rz / rlen;
                    }
                }
            }
            effects[3][0] = sx;
            effects[3][1] = sy;
            effects[3][2] = sz;
            effects[3][3] = 0.0f;
        }
        effects[4][0] = (float) scene->photo_filter;
        effects[4][1] = scene->day.active ? scene->day.night : 0.0f;
    }

    const bool scaled = BGFX_HANDLE_IS_VALID(sScene.composed.buffer);
    if (scaled) {
        next_view(sScene.composed.buffer, 0, 0, sSceneWidth, sSceneHeight, BGFX_CLEAR_NONE, 0);
    } else {
        next_view(sWindow, 0, 0, sWidth, sHeight, BGFX_CLEAR_DEPTH, 0);
    }
    set_scene_uniforms();
    bgfx_set_uniform(sScene.under, under, 1);
    bgfx_set_uniform(sScene.air, air, 1);
    bgfx_set_uniform(sScene.effects, effects, 5);
    bgfx_set_texture(0, sTexUniforms[0], from->color, POINT_FLAGS);
    bgfx_set_texture(1, sTexUniforms[1], from->depth, POINT_FLAGS);
    bgfx_set_texture(2, sScene.shadows, sScene.shadow.color, SCREEN_FLAGS | BGFX_SAMPLER_MIP_POINT);
    bgfx_set_texture(3, sScene.marks_texture, sScene.marks.color, POINT_FLAGS);
    bgfx_set_texture(4, sScene.occlusion_texture, sScene.occlusion.color, POINT_FLAGS);
    bgfx_set_texture(5, sScene.bloom_texture, sScene.bloom[0].color, SCREEN_FLAGS);
    bgfx_set_texture(6, sScene.sun_shadows, sScene.sun_shadow.color, POINT_FLAGS);
    draw_screen(sScene.final, WRITE_COLOR);
    draw_lamps(from);

    if (scaled) {
        // Enlarge the finished 3D scene onto the window with bilinear filtering, before the HUD
        static const float color_copy[4] = { 0, 0, 0, 5 }, zero[4] = { 0 };
        const float corners[3][2] = { { -1.0f, -1.0f }, { 3.0f, -1.0f }, { -1.0f, 3.0f } };
        const bool bottom_left = bgfx_get_caps()->originBottomLeft;
        bgfx_transient_vertex_buffer_t quad;
        next_view(sWindow, 0, 0, sWidth, sHeight, BGFX_CLEAR_DEPTH, 0);
        bgfx_alloc_transient_vertex_buffer(&quad, 3, &sLayout);
        for (int i = 0; i < 3; i++) {
            struct Vertex *v = (struct Vertex *) (quad.data + i * sizeof(struct Vertex));
            memset(v, 0, sizeof(*v));
            v->position[0] = corners[i][0];
            v->position[1] = corners[i][1];
            v->position[3] = 1.0f;
            v->tex[0] = corners[i][0] * 0.5f + 0.5f;
            v->tex[1] = bottom_left ? (corners[i][1] * 0.5f + 0.5f) : (0.5f - corners[i][1] * 0.5f);
        }
        bgfx_set_texture(0, sTexUniforms[0], sScene.composed.color, SCREEN_FLAGS);
        bgfx_set_texture(1, sTexUniforms[1], sTextures[0].handle, 0);
        bgfx_set_uniform(sColorUniform, color_copy, 1);
        bgfx_set_uniform(sAlphaUniform, zero, 1);
        bgfx_set_uniform(sOptionsUniform, zero, 1);
        bgfx_set_uniform(sFrameUniform, zero, 1);
        bgfx_set_state(WRITE_COLOR, 0);
        bgfx_set_transient_vertex_buffer(0, &quad, 0, 3);
        bgfx_submit(sView, sGameProgram, 0, BGFX_DISCARD_ALL);
    }

    sInScene = false;
    sViewportChanged = true;
    sScene.caster = 0;
    sScene.num_draws = 0;
    sScene.num_world_draws = 0;
    sScene.num_hidden_world = 0;
}

static void begin_scene(void) {
    sScene.blown = sTime < 0.1f ? 0.0f : sScene.blown + gSceneEffects.wind / (30 * gFramesPerUpdate);
    sScene.behind_copied = false;
    sScene.caster = 0;
    sScene.num_draws = 0;
    sScene.num_world_draws = 0;
    sScene.num_hidden_world = 0;
    sInScene = true;
    sSceneWidth = sWidth;
    sSceneHeight = sHeight;
    if (gSceneEffects.valid) {
        scale_scene_size(&sSceneWidth, &sSceneHeight);
    }
    update_targets();
    next_view(sScene.scene.buffer, 0, 0, sSceneWidth, sSceneHeight, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x000000FF);
    bgfx_touch(sView);
    sViewportChanged = true;
}
