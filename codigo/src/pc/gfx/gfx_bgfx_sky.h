// Part of gfx_bgfx.c: clouds that move with the wind over the picture that the original has for a sky, day and night, and what
// shines at night. The same as in gfx_metal_sky.h and gfx_metal_lamps.h.

#define SKY_VECTORS 13 // Of u_sky in shaders/sky.sh

enum SkyKind { SKY_USUAL, SKY_BLACK_TREES, SKY_ABOVE_SEA, SKY_AMONG_CLOUDS, NUM_SKY_KINDS };

struct Lamp {
    float position[3], reach;
    float facing[3], half_width;
    float half_height, strength, kind, unused; // Kind: 0 = window, 1 = firefly
};
#define MAX_FIREFLIES 180
#define FIREFLY_SPACING 390.0f

static struct {
    bgfx_program_handle_t programs[NUM_SKY_KINDS], lamp_program;
    bgfx_uniform_handle_t uniforms;
    struct Shape square;
} sSky;

static void init_sky(enum Renderer renderer) {
    static const float corners[4][4] = { { -1, -1, 0, 1 }, { 1, -1, 0, 1 }, { -1, 1, 0, 1 }, { 1, 1, 0, 1 } };
    static const uint16_t indices[6] = { 0, 1, 2, 2, 1, 3 };
    sSky.programs[SKY_USUAL] = new_program(SHADER(vs_screen), SHADER(fs_sky));
    sSky.programs[SKY_BLACK_TREES] = new_program(SHADER(vs_screen), SHADER(fs_night_sky));
    sSky.programs[SKY_ABOVE_SEA] = new_program(SHADER(vs_screen), SHADER(fs_day_sky));
    sSky.programs[SKY_AMONG_CLOUDS] = new_program(SHADER(vs_screen), SHADER(fs_cloud_sky));
    sSky.lamp_program = new_program(SHADER(vs_lamp), SHADER(fs_lamp));
    sSky.uniforms = new_uniform("u_sky", SKY_VECTORS);
    sSky.square = new_shape(corners, 4, indices, 6);
    gCanDrawClouds = true;
}

// Right after the picture, before the rest of the scene
static void gfx_bgfx_draw_sky(int background) {
    // Colors of the originals. The opacity of the new sky is 0 where the picture itself moves.
    static const struct { bool used; float top[3], horizon[4], cloud[4], low, high; } looks[] = {
        [0] = { true, { 0.25f, 0.27f, 1.00f }, { 0.34f, 0.70f, 1.00f, 1.0f }, { 1.00f, 1.00f, 1.00f, 0.50f }, 0.10f, 0.42f }, // Sea
        [3] = { true, { 0.02f, 0.03f, 0.42f }, { 0.12f, 0.25f, 0.98f, 1.0f }, { 1.00f, 1.00f, 1.00f, 0.16f }, 0.30f, 0.75f }, // Below clouds
        [4] = { true, { 0.55f, 0.56f, 0.90f }, { 0.80f, 0.77f, 0.91f, 1.0f }, { 0.95f, 0.94f, 0.99f, 0.70f }, 0.28f, 0.65f }, // Snow mountains
        [5] = { true, { 0.25f, 0.25f, 0.94f }, { 0.42f, 0.78f, 0.80f, 1.0f }, { 0.98f, 0.99f, 0.93f, 0.46f }, 0.40f, 0.80f }, // Desert
        [6] = { true, { 0 }, { 0 }, { 0 }, 0.0f, 0.0f }, // Haunted, at night
        [8] = { true, { 0.20f, 0.45f, 0.85f }, { 0.20f, 0.45f, 0.85f, 0.0f }, { 1.00f, 1.00f, 1.00f, 0.0f }, 0.02f, 0.30f }, // Above clouds
    };
    const struct SceneEffects *scene = &gSceneEffects;
    const struct SceneDay *day = &scene->day;
    if (!sInScene || !scene->valid || scene->underwater || background < 0
        || background >= (int) (sizeof(looks) / sizeof(looks[0])) || !looks[background].used) {
        return;
    }
    const enum SkyKind kind = background == 6 ? SKY_BLACK_TREES : !day->active ? SKY_USUAL : background == 0 ? SKY_ABOVE_SEA
        : background == 3 && (day->own_haze > 0.0f || (configClouds && scene->clouds > 0.0f)) ? SKY_AMONG_CLOUDS : SKY_USUAL;
    const float back = scene->particles.halfway ? 0.5f : 0.0f; // This is the frame between two updates
    float u[SKY_VECTORS][4] = { { 0 } };

    // How far the middle of the screen is above the horizon of the picture, as in calculate_skybox_scaled_y
    const float pitch = asinf(fminf(fmaxf(-scene->axes[1][2], -1.0f), 1.0f)) * 57.29578f;
    u[0][0] = (fminf(fmaxf(4.0f * pitch + 600.0f, 240.0f), 960.0f) - 600.0f) / 120.0f;
    u[0][1] = configClouds ? scene->clouds : 0.0f;
    u[0][2] = scene->snow > 0.0f;
    u[0][3] = scene->particles.time;
    memcpy(u[1], looks[background].top, sizeof(looks[0].top));
    memcpy(u[2], looks[background].horizon, sizeof(u[2]));
    memcpy(u[3], looks[background].cloud, sizeof(u[3]));
    memcpy(u[4], scene->haze_color, sizeof(scene->haze_color));
    for (int a = 0; a < 2; a++) {
        u[5][a] = scene->cloud_travel[a] - scene->cloud_step[a] * back;
    }
    u[5][2] = looks[background].low;
    u[5][3] = looks[background].high;
    if (kind == SKY_ABOVE_SEA || kind == SKY_AMONG_CLOUDS) {
        memcpy(u[10], u[1], 3 * sizeof(u[0])); // Those of the original
        memcpy(u[1], day->top, sizeof(day->top));
        u[1][3] = day->night;
        memcpy(u[2], day->horizon, sizeof(day->horizon));
        memcpy(u[3], day->cloud, sizeof(day->cloud));
        u[3][3] = configClouds ? u[3][3] * (1.0f - 0.35f * day->night) : 0.0f;
        u[4][3] = day->bright;
        memcpy(u[6], day->under, sizeof(day->under));
        // Rain clouds are dark below too
        u[6][3] = kind == SKY_AMONG_CLOUDS ? day->own_haze + (1.0f - day->own_haze) * u[0][1] : 0.0f;
        memcpy(u[7], day->add, sizeof(day->add));
        u[7][3] = day->keep;
        memcpy(u[8], day->sun, sizeof(day->sun));
        u[8][3] = day->own_haze * (1.0f - day->night);
        memcpy(u[9], day->moon, sizeof(day->moon));
    }

    if (kind == SKY_AMONG_CLOUDS) {
        copy_scene();
    }
    next_view(sScene.scene.buffer, 0, 0, sSceneWidth, sSceneHeight, BGFX_CLEAR_NONE, 0);
    sViewportChanged = true;
    set_scene_uniforms();
    bgfx_set_uniform(sSky.uniforms, u, SKY_VECTORS);
    if (kind == SKY_AMONG_CLOUDS) {
        bgfx_set_texture(2, sScene.behind, sScene.copy.color, POINT_FLAGS);
    }
    // The alpha of the scene has another meaning
    draw_screen(sSky.programs[kind], BGFX_STATE_WRITE_RGB | BGFX_STATE_MSAA | (kind == SKY_BLACK_TREES
        ? BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_DST_COLOR, BGFX_STATE_BLEND_SRC_ALPHA)
        : BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA)));
}

/* What shines at night: the windows of the castle, with their light on the walls, and fireflies */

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

// On the finished picture, in the last view. The scene is what it was made from.
static void draw_lamps(const struct Target *from) {
    const struct SceneEffects *scene = &gSceneEffects;
    const struct SceneDay *day = &scene->day;
    const bool has_night = day->active && day->night > 0.0f;
    const bool has_local = !day->active && day->num_lamps > 0;
    if (!scene->valid || (!has_night && !has_local)) {
        return;
    }
    static struct Lamp list[MAX_SCENE_LAMPS + MAX_FIREFLIES];
    int count = 0;
    const float time = scene->particles.time;
    float on = day->active ? fminf(fmaxf((day->night - 0.15f) / 0.5f, 0.0f), 1.0f) : 1.0f;
    for (int i = 0; i < day->num_lamps && on > 0.0f; i++) {
        const struct SceneLamp *lamp = &day->lamps[i];
        bool point_torch = lamp->facing[0] == 0.0f && lamp->facing[1] == 0.0f && lamp->facing[2] == 0.0f;
        bool lava_glow = lamp->facing[0] == 0.0f && lamp->facing[1] > 0.9f && lamp->facing[2] == 0.0f;
        if (point_torch) {
            float dx = scene->camera[0] - lamp->position[0];
            float dz = scene->camera[2] - lamp->position[2];
            float len = sqrtf(dx * dx + dz * dz);
            float fx = len > 1.0f ? dx / len : 0.0f;
            float fz = len > 1.0f ? dz / len : 1.0f;
            float flicker = 0.54f + 0.10f * sinf(time * 6.8f + i * 2.3f) + 0.05f * sinf(time * 14.1f + i * 4.7f);
            struct Lamp *l = &list[count++];
            *l = (struct Lamp) {
                .position = { lamp->position[0] - fx * 35.0f, lamp->position[1], lamp->position[2] - fz * 35.0f },
                .reach = 620.0f,
                .facing = { fx, 0.0f, fz },
                .half_width = lamp->half_width,
                .half_height = lamp->half_height,
                .strength = flicker,
            };
        } else if (lava_glow) {
            float pulse = 0.32f + 0.07f * sinf(time * 2.3f + i * 1.1f);
            struct Lamp *l = &list[count++];
            *l = (struct Lamp) {
                .position = { lamp->position[0], lamp->position[1], lamp->position[2] },
                .reach = 1100.0f,
                .facing = { 0.0f, 1.0f, 0.0f },
                .half_width = lamp->half_width,
                .half_height = lamp->half_height,
                .strength = pulse,
            };
        } else {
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
    }
    float fireflies = has_night ? fminf(fmaxf((day->night - 0.5f) / 0.5f, 0.0f), 1.0f) * (1.0f - fminf(scene->wetness * 2.0f, 1.0f)) : 0.0f;
    if (scene->particles.visible && !scene->underwater && fireflies > 0.0f) {
        count += add_fireflies(list + count, fireflies);
    }
    if (count == 0) {
        return;
    }
    bgfx_instance_data_buffer_t copies;
    if ((int) bgfx_get_avail_instance_data_buffer(count, sizeof(struct Lamp)) < count) {
        return;
    }
    bgfx_alloc_instance_data_buffer(&copies, count, sizeof(struct Lamp));
    memcpy(copies.data, list, count * sizeof(struct Lamp));
    bgfx_set_instance_data_buffer(&copies, 0, count);
    bgfx_set_vertex_buffer(0, sSky.square.vertices, 0, UINT32_MAX);
    bgfx_set_index_buffer(sSky.square.indices, 0, sSky.square.num_indices);
    set_scene_uniforms();
    bgfx_set_texture(0, sTexUniforms[0], from->color, POINT_FLAGS);
    bgfx_set_texture(1, sTexUniforms[1], from->depth, POINT_FLAGS);
    bgfx_set_state(BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_COLOR), 0); // Never gets too bright
    bgfx_submit(sView, sSky.lamp_program, 0, BGFX_DISCARD_ALL);
}
