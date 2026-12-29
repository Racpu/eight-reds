// Part of gfx_bgfx.c: clouds that move with the wind over the picture that the original has for a sky, day and night, and what
// shines at night. The same as in gfx_metal_sky.h and gfx_metal_lamps.h.

#define SKY_VECTORS 13 // Of u_sky in shaders/sky.sh

enum SkyKind { SKY_USUAL, SKY_BLACK_TREES, SKY_ABOVE_SEA, SKY_AMONG_CLOUDS, NUM_SKY_KINDS };

struct Lamp {
    float position[3], reach;
    float facing[3], half_width;
    float half_height, strength, kind, unused; // Kind: 0 = window, 1 = firefly, 2 = colored point light, 3 = butterfly, 4 = seagull, 5 = castle sunbeam dust mote
};
#define MAX_FIREFLIES 180
#define MAX_BUTTERFLIES 36
#define MAX_SEAGULLS 10
#define MAX_CASTLE_DUST 58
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
    const enum SkyKind kind = background == 6 ? SKY_BLACK_TREES
        : !day->active ? SKY_USUAL
        : (background == 0 || background == 4 || background == 5) ? SKY_ABOVE_SEA
        : (background == 3 || background == 8) && (day->own_haze > 0.0f || (configClouds && scene->clouds > 0.0f)) ? SKY_AMONG_CLOUDS
        : SKY_USUAL;
    const float back = scene->particles.halfway ? 0.5f : 0.0f; // This is the frame between two updates
    float u[SKY_VECTORS][4] = { { 0 } };

    // How far the middle of the screen is above the horizon of the picture, as in calculate_skybox_scaled_y
    const float pitch = asinf(fminf(fmaxf(-scene->axes[1][2], -1.0f), 1.0f)) * 57.29578f;
    u[0][0] = (fminf(fmaxf(4.0f * pitch + 600.0f, 240.0f), 960.0f) - 600.0f) / 120.0f;
    u[0][1] = configClouds ? scene->clouds : 0.0f;
    u[0][2] = (scene->snow > 0.0f || background == 4) ? 1.0f : 0.0f;
    u[0][3] = scene->particles.time;
    memcpy(u[1], looks[background].top, sizeof(looks[0].top));
    memcpy(u[2], looks[background].horizon, sizeof(u[2]));
    memcpy(u[3], looks[background].cloud, sizeof(u[3]));
    u[3][3] *= configClouds ? fminf(fmaxf(scene->cloud_cover, 0.0f), 1.0f) : 0.0f;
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
        u[3][3] *= (1.0f - 0.35f * day->night);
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
    // Cloud sea (+1) below sky stages; full 360 live procedural sky (-1) on 3D Ocean & 3D Alpine Snow vistas (zero bright daytime skybox bleed!);
    // Desert (+0.25) keeps painted dunes with enhanced sunset/night tinting and no sea ripples
    const bool vista_enhanced = (configTrees || configHaze || configClouds);
    const bool vista_full_sky = vista_enhanced && (
        (background == 0 && (scene->vista_biome == 1 || scene->vista_biome == 2 || scene->vista_biome == 6))
        || (background == 4 && day->active && scene->vista_biome == 4)
    );
    u[10][3] = (background == 3 || background == 8) ? 1.0f : (vista_full_sky ? -1.0f : ((background == 4 || background == 5) ? 0.25f : 0.0f));
    // Natural rainbow after rain showers (while puddles glisten and sun returns) or during light sunshowers
    if (scene->open_sky && scene->snow <= 0.0f && configRain && configWeather != 1 && day->night < 0.38f) {
        const float day_vis = fmaxf(0.0f, 1.0f - day->night / 0.38f);
        const float sun_up = day->active ? fminf(fmaxf((day->sun[1] + 0.02f) / 0.16f, 0.0f), 1.0f) : 1.0f;
        const float post_rain = fminf(1.0f, scene->puddles * 1.45f) * fmaxf(0.0f, 1.0f - scene->wetness * 1.35f);
        const float sunshower = fmaxf(0.0f, 1.0f - fabsf(scene->wetness - 0.28f) / 0.26f) * (1.0f - 0.50f * scene->clouds);
        u[9][3] = fminf(1.0f, fmaxf(post_rain, sunshower * 0.85f)) * day_vis * sun_up;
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
    draw_world_beyond(u);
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

// Daytime butterflies hovering above grassy lawns & flower beds in sunny dry weather
static int add_butterflies(struct Lamp *list, float visible) {
    const struct SceneEffects *scene = &gSceneEffects;
    const struct SceneParticles *air = &scene->particles;
    const float time = air->time - (air->halfway ? air->seconds_per_update * 0.5f : 0.0f), reach = 1350.0f;
    const float spacing = 520.0f;
    int count = 0;
    int x0 = (int) floorf((scene->camera[0] - reach) / spacing), z0 = (int) floorf((scene->camera[2] - reach) / spacing);
    int number = (int) (2.0f * reach / spacing) + 1;
    static const float palette[4][3] = {
        { 1.00f, 0.78f, 0.18f }, // Monarch gold
        { 1.00f, 0.54f, 0.16f }, // Warm orange
        { 0.52f, 0.84f, 1.00f }, // Sky blue
        { 1.00f, 0.96f, 0.74f }, // Cream white
    };

    for (int z = z0; z <= z0 + number && count < MAX_BUTTERFLIES; z++) {
        for (int x = x0; x <= x0 + number && count < MAX_BUTTERFLIES; x++) {
            uint32_t seed = (uint32_t) x * 2654435761u ^ (uint32_t) z * 2246822519u ^ 0x9e3779b9u;
            for (int i = 0; i < 3; i++) {
                firefly_random(&seed);
            }
            if (firefly_random(&seed) > 0.55f) {
                continue;
            }
            float px = (x + firefly_random(&seed)) * spacing, pz = (z + firefly_random(&seed)) * spacing;
            float up = 38.0f + 95.0f * firefly_random(&seed);
            float phase = 6.283f * firefly_random(&seed), speed = 0.85f + 0.55f * firefly_random(&seed);
            int colorIdx = (int) (firefly_random(&seed) * 4.0f) & 3;
            int cx = (int) floorf(px / PARTICLE_CELL_SIZE), cz = (int) floorf(pz / PARTICLE_CELL_SIZE);
            if (cx < air->first_cell[0] || cz < air->first_cell[1] || cx >= air->first_cell[0] + PARTICLE_CELLS || cz >= air->first_cell[1] + PARTICLE_CELLS) {
                continue;
            }
            const struct ParticleCell *cell = &air->cells[cz & (PARTICLE_CELLS - 1)][cx & (PARTICLE_CELLS - 1)];
            if (cell->water > 0.0f || cell->height < -19000.0f || fabsf(cell->slope[0]) + fabsf(cell->slope[1]) > 0.75f) {
                continue;
            }
            float dx = px - scene->camera[0], dz = pz - scene->camera[2], away = sqrtf(dx * dx + dz * dz);
            float strength = visible * fminf(fmaxf((reach - away) / 360.0f, 0.0f), 1.0f);
            if (strength <= 0.02f) {
                continue;
            }
            float t = time * speed + phase;
            float bx = px + 68.0f * sinf(t * 0.72f) + 24.0f * cosf(t * 1.9f);
            float by = cell->height + up + 26.0f * sinf(t * 1.35f + 0.7f) + 8.0f * sinf(t * 5.4f);
            float bz = pz + 68.0f * cosf(t * 0.58f) + 22.0f * sinf(t * 1.6f);
            list[count++] = (struct Lamp) {
                .position = { bx, by, bz },
                .reach = 15.0f + 0.008f * away,
                .facing = { palette[colorIdx][0], palette[colorIdx][1], palette[colorIdx][2] },
                .half_width = time * 11.5f + phase, // Wing flap phase
                .half_height = 0.35f * sinf(t * 1.1f), // Gentle body roll
                .strength = strength,
                .kind = 3.0f,
            };
        }
    }
    return count;
}

// Distant coastal seagulls gliding lazily high in the sunny open sky
static int add_seagulls(struct Lamp *list, float visible) {
    const struct SceneEffects *scene = &gSceneEffects;
    const float time = scene->particles.time;
    int count = 0;
    for (int i = 0; i < MAX_SEAGULLS; i++) {
        float phase = i * 1.73f + 0.4f;
        float radius = 2600.0f + 420.0f * (i % 4);
        float ang = time * (0.045f + 0.008f * (i % 3)) * ((i & 1) ? 1.0f : -1.0f) + phase;
        float gx = scene->camera[0] + cosf(ang) * radius;
        float gz = scene->camera[2] + sinf(ang) * radius;
        float gy = fmaxf(scene->camera[1], 400.0f) + 1250.0f + 260.0f * (i % 3) + 75.0f * sinf(time * 0.4f + phase);
        list[count++] = (struct Lamp) {
            .position = { gx, gy, gz },
            .reach = 95.0f + 16.0f * (i % 3),
            .facing = { 0.92f, 0.94f, 0.98f },
            .half_width = time * 2.4f + phase * 3.0f,
            .half_height = 0.0f,
            .strength = visible * 0.85f,
            .kind = 4.0f,
        };
    }
    return count;
}

// Drifting sunlit golden dust motes floating inside Peach's Castle skylight & stained glass beams
static int add_castle_dust(struct Lamp *list, float beam_mood) {
    const struct SceneEffects *scene = &gSceneEffects;
    const float time = scene->particles.time;
    const float bx = scene->castle_sun[0], by = scene->castle_sun[1], bz = scene->castle_sun[2];
    const bool is_moon = beam_mood < 0.66f;
    const bool is_sunset = !is_moon && beam_mood < 0.82f;
    const float cr = is_moon ? 0.72f : 1.00f;
    const float cg = is_moon ? 0.86f : is_sunset ? 0.76f : 0.94f;
    const float cb = is_moon ? 1.00f : is_sunset ? 0.48f : 0.68f;
    int count = 0;

    // 42 golden motes inside the Grand Hall skylight column
    for (int i = 0; i < 42; i++) {
        uint32_t seed = (uint32_t) (i + 1) * 2654435761u ^ 0x517cc1b7u;
        float r0 = firefly_random(&seed), r1 = firefly_random(&seed), r2 = firefly_random(&seed), r3 = firefly_random(&seed);
        float ang = r0 * 6.2831853f + time * (0.05f + 0.04f * r3) * ((i & 1) ? 1.0f : -1.0f);
        float rad = (35.0f + 335.0f * sqrtf(r1));
        float h = fmodf(r2 * 1020.0f + time * (10.0f + 9.0f * r3), 1020.0f) + 45.0f;
        float px = bx + cosf(ang) * rad + 26.0f * sinf(time * 0.42f + r0 * 6.28f);
        float py = by + h;
        float pz = bz + sinf(ang) * rad + 26.0f * cosf(time * 0.37f + r1 * 6.28f);
        float dx = px - scene->camera[0], dy = py - scene->camera[1], dz = pz - scene->camera[2];
        float away = sqrtf(dx * dx + dy * dy + dz * dz);
        if (away > 2400.0f) {
            continue;
        }
        float twinkle = 0.45f + 0.55f * sinf(time * (1.2f + 1.8f * r3) + r0 * 25.0f);
        float edge = 1.0f - fminf(fmaxf((away - 1500.0f) / 900.0f, 0.0f), 1.0f);
        list[count++] = (struct Lamp) {
            .position = { px, py, pz },
            .reach = 5.5f + 3.5f * r3 + 0.003f * away,
            .facing = { cr, cg, cb },
            .strength = 0.52f * twinkle * edge,
            .kind = 5.0f,
        };
    }

    // 16 rose-gold motes inside the Princess's Secret Slide stained glass sunbeam
    const float sx = -7030.0f, sy = 840.0f, sz = -5810.0f;
    float sdx = scene->camera[0] - sx, sdz = scene->camera[2] - sz;
    if (sdx * sdx + sdz * sdz < 2400.0f * 2400.0f) {
        for (int i = 0; i < 16; i++) {
            uint32_t seed = (uint32_t) (i + 71) * 2246822519u ^ 0x9e3779b9u;
            float r0 = firefly_random(&seed), r1 = firefly_random(&seed), r2 = firefly_random(&seed), r3 = firefly_random(&seed);
            float ang = r0 * 6.2831853f + time * 0.06f;
            float rad = 20.0f + 220.0f * sqrtf(r1);
            float h = fmodf(r2 * 480.0f + time * (8.0f + 7.0f * r3), 480.0f) + 25.0f;
            float px = sx + cosf(ang) * rad;
            float py = sy + h;
            float pz = sz + sinf(ang) * rad;
            float twinkle = 0.48f + 0.52f * sinf(time * (1.3f + 1.6f * r3) + r1 * 21.0f);
            float r_col = (i % 3 == 0) ? 1.00f : (i % 3 == 1) ? 1.00f : 0.65f;
            float g_col = (i % 3 == 0) ? 0.68f : (i % 3 == 1) ? 0.90f : 0.88f;
            float b_col = (i % 3 == 0) ? 0.82f : (i % 3 == 1) ? 0.54f : 1.00f;
            list[count++] = (struct Lamp) {
                .position = { px, py, pz },
                .reach = 5.0f + 3.0f * r3,
                .facing = { r_col, g_col, b_col },
                .strength = 0.58f * twinkle * (is_moon ? 0.6f : 1.0f),
                .kind = 5.0f,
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
    const bool has_local = day->num_lamps > 0;
    const bool has_castle_dust = configParticles > 0 && configBloom && !scene->underwater && scene->castle_sun[3] > 0.45f;
    const bool sunny_day = scene->open_sky && !scene->underwater && (!day->active || day->night < 0.25f) && scene->wetness < 0.15f && scene->snow <= 0.0f;
    const float butterfly_vis = (sunny_day && scene->particles.visible && scene->particles.leaves > 0.15f)
        ? fminf(1.0f, scene->particles.leaves * 1.4f) * (1.0f - scene->wetness * 6.0f) * (day->active ? 1.0f - day->night * 4.0f : 1.0f) : 0.0f;
    const float seagull_vis = (!sVista.ready && sunny_day && configParticles > 0 && scene->clouds < 0.65f)
        ? (1.0f - scene->clouds) * (day->active ? 1.0f - day->night * 4.0f : 1.0f) : 0.0f;
    if (!scene->valid || (!has_night && !has_local && !has_castle_dust && butterfly_vis <= 0.01f && seagull_vis <= 0.01f)) {
        return;
    }
    static struct Lamp list[MAX_SCENE_LAMPS + MAX_FIREFLIES + MAX_BUTTERFLIES + MAX_SEAGULLS + MAX_CASTLE_DUST];
    int count = 0;
    const float time = scene->particles.time;
    float on = day->active ? fminf(fmaxf((day->night - 0.15f) / 0.5f, 0.0f), 1.0f) : 1.0f;
    for (int i = 0; i < day->num_lamps; i++) {
        const struct SceneLamp *lamp = &day->lamps[i];
        if (lamp->kind == 2) {
            float pulse = 0.88f + 0.12f * sinf(time * (lamp->half_height > 0.5f ? 3.2f : 5.5f) + i * 1.7f);
            struct Lamp *l = &list[count++];
            *l = (struct Lamp) {
                .position = { lamp->position[0], lamp->position[1], lamp->position[2] },
                .reach = lamp->reach > 1.0f ? lamp->reach : 420.0f,
                .facing = { lamp->color[0], lamp->color[1], lamp->color[2] },
                .half_width = lamp->half_height,
                .half_height = 0.0f,
                .strength = lamp->half_width * pulse,
                .kind = 2.0f,
            };
            continue;
        }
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
        } else if (on > 0.0f) {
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
    if (butterfly_vis > 0.01f) {
        count += add_butterflies(list + count, butterfly_vis);
    }
    if (seagull_vis > 0.01f) {
        count += add_seagulls(list + count, seagull_vis);
    }
    if (has_castle_dust) {
        count += add_castle_dust(list + count, scene->castle_sun[3]);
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
