// Part of gfx_bgfx.c: rain, snow, sand, embers, leaves, bubbles and what is thrown up by the player. The same as in
// gfx_metal_particles.h: the GPU works out where each particle is, so that there can be thousands of them.

// Must match shaders/particles.sh
enum ParticleLayer {
    LAYER_RAIN, LAYER_RAIN_SPLASH, LAYER_RAIN_MIST, LAYER_SNOW, LAYER_DRIFT, LAYER_SAND, LAYER_DUST, LAYER_EMBERS, LAYER_WIND, LAYER_LEAVES,
    LAYER_POLLEN, LAYER_SPECKS, LAYER_BUBBLES, LAYER_BURSTS, LAYER_TREASURES
};

#define PARTICLE_VECTORS 23
// A picture with what the shader looks up: the height of the ground, and below it these, one after the other
#define FIRST_BURST 0
#define FIRST_TREASURE 64
#define FIRST_LEAF 320
#define PARTICLE_ITEMS (FIRST_LEAF + 3 * MAX_SCENE_LEAVES)
#define PARTICLE_ROWS (PARTICLE_CELLS + (PARTICLE_ITEMS + PARTICLE_CELLS - 1) / PARTICLE_CELLS)

static struct {
    bgfx_program_handle_t program;
    bgfx_uniform_handle_t uniforms, texture;
    bgfx_texture_handle_t picture;
    float values[PARTICLE_VECTORS][4];
} sParticles;

static void init_particles(enum Renderer renderer) {
    _Static_assert(PARTICLE_GROUPS == 8 && PARTICLE_CELLS == 64 && PARTICLE_CELL_SIZE == 56.0f, "the constants in vs_particle.sc are different");
    _Static_assert(2 * MAX_PARTICLE_BURSTS <= FIRST_TREASURE && FIRST_TREASURE + 2 * MAX_SCENE_TREASURES <= FIRST_LEAF, "there is no room");
    sParticles.program = new_program(SHADER(vs_particle), SHADER(fs_particle));
    sParticles.uniforms = new_uniform("u_particles", PARTICLE_VECTORS);
    sParticles.texture = new_uniform("s_particles", 0);
    sParticles.picture = bgfx_create_texture_2d(PARTICLE_CELLS, PARTICLE_ROWS, false, 1, BGFX_TEXTURE_FORMAT_RGBA32F, POINT_FLAGS, NULL, 0);
    gCanDrawParticles = true;
}

static void draw_particle_layer(enum ParticleLayer layer, float count, float size, float height, float amount) {
    static const float densities[] = { 0.4f, 1.0f, 2.0f };
    const float l[4] = { layer, size, height, amount };

    if (layer != LAYER_BURSTS && layer != LAYER_TREASURES && layer != LAYER_LEAVES) {
        count *= densities[configParticles <= 2 ? configParticles : 1];
    }
    if (count < 1.0f) {
        return;
    }
    memcpy(sParticles.values[22], l, sizeof(l));
    set_scene_uniforms();
    bgfx_set_uniform(sParticles.uniforms, sParticles.values, PARTICLE_VECTORS);
    bgfx_set_texture(0, sParticles.texture, sParticles.picture, POINT_FLAGS);
    bgfx_set_vertex_buffer(0, sSky.square.vertices, 0, UINT32_MAX);
    bgfx_set_index_buffer(sSky.square.indices, 0, sSky.square.num_indices);
    bgfx_set_instance_count((uint32_t) count);
    // The alpha of the scene has another meaning
    bgfx_set_state(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_MSAA
                   | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA), 0);
    bgfx_submit(sView, sParticles.program, 0, BGFX_DISCARD_ALL);
}

static void update_particle_picture(void) {
    const struct SceneEffects *scene = &gSceneEffects;
    const struct SceneParticles *air = &scene->particles;
    const float now = air->halfway ? 0.5f : 1.0f; // Between two updates
    const int leaves = scene->underwater ? 0 : air->num_leaves, items = FIRST_LEAF + 3 * leaves;
    const int rows = PARTICLE_CELLS + (items + PARTICLE_CELLS - 1) / PARTICLE_CELLS;
    const bgfx_memory_t *memory = bgfx_alloc(PARTICLE_CELLS * rows * 4 * sizeof(float));
    float (*to)[4] = (float (*)[4]) memory->data + PARTICLE_CELLS * PARTICLE_CELLS;

    _Static_assert(sizeof(air->cells) == PARTICLE_CELLS * PARTICLE_CELLS * 4 * sizeof(float), "a cell is one pixel");
    memset(memory->data, 0, memory->size);
    memcpy(memory->data, air->cells, sizeof(air->cells));
    for (int i = 0; i < MAX_PARTICLE_BURSTS; i++) {
        const struct ParticleBurst *burst = &air->bursts[i];
        float (*b)[4] = &to[FIRST_BURST + 2 * i];
        memcpy(b[0], burst->position, sizeof(burst->position));
        b[0][3] = burst->start;
        b[1][0] = burst->strength;
        b[1][1] = burst->kind;
    }
    for (int i = 0; i < scene->num_treasures; i++) {
        const struct SceneTreasure *treasure = &scene->treasures[i];
        float (*t)[4] = &to[FIRST_TREASURE + 2 * i];
        for (int a = 0; a < 3; a++) {
            t[0][a] = treasure->last[a] + (treasure->position[a] - treasure->last[a]) * now;
        }
        t[0][3] = treasure->radius;
        t[1][0] = treasure->kind;
    }
    for (int i = 0; i < leaves; i++) {
        const struct SceneLeaf *leaf = &air->leaf[i], *last = &air->leaf_last[i];
        float (*l)[4] = &to[FIRST_LEAF + 3 * i];
        for (int a = 0; a < 3; a++) {
            l[0][a] = last->position[a] + (leaf->position[a] - last->position[a]) * now;
            l[1][a] = leaf->normal[a];
            l[2][a] = last->turn[a] + (leaf->turn[a] - last->turn[a]) * now;
        }
        l[0][3] = leaf->size;
        l[1][3] = leaf->lies;
        l[2][3] = leaf->color;
    }
    bgfx_update_texture_2d(sParticles.picture, 0, 0, 0, 0, PARTICLE_CELLS, rows, memory, UINT16_MAX);
}

// Into the scene, when all the rest of it is there
static void draw_particles(void) {
    const struct SceneEffects *scene = &gSceneEffects;
    const struct SceneParticles *air = &scene->particles;
    const float back = air->halfway ? 0.5f : 0.0f; // This is the frame between two updates
    float (*u)[4] = sParticles.values;

    memset(u, 0, sizeof(sParticles.values));
    for (int a = 0; a < 3; a++) {
        for (int i = 0; i < PARTICLE_GROUPS; i++) {
            u[i][a] = air->travel[i][a] - air->step[i][a] * back;
            u[PARTICLE_GROUPS + i][a] = air->step[i][a] * 30.0f;
        }
        u[16][a] = scene->camera[a] - scene->axes[a][2] * (a == 1 ? 300.0f : 740.0f);
        u[17][a] = air->wind[a] * 30.0f;
        u[18][a] = air->pollen_travel[a] - (air->seconds_per_update > 0.0f ? air->pollen_step[a] * back : 0.0f);
        u[19][a] = air->light[a];
        u[20][a] = air->tint[a];
    }
    u[16][3] = air->time - air->seconds_per_update * back;
    u[20][3] = air->water_level;
    u[21][0] = air->first_cell[0];
    u[21][1] = air->first_cell[1];
    if (scene->underwater) {
        static const float waters[4][3] = { { 0.10f, 0.42f, 0.78f }, { 0.10f, 0.42f, 0.78f }, { 0.06f, 0.46f, 0.52f }, { 0.05f, 0.50f, 0.62f } };
        memcpy(u[20], waters[sScene.water], sizeof(waters[0]));
    }
    update_particle_picture();
    next_view(sScene.scene.buffer, 0, 0, sSceneWidth, sSceneHeight, BGFX_CLEAR_NONE, 0);
    sViewportChanged = true;

    if (scene->num_treasures > 0) {
        draw_particle_layer(LAYER_TREASURES, scene->num_treasures * 9, 2048, 1024, 1.0f);
    }
    const float amount = air->amount, blow = scene->wind;
    if (scene->underwater) {
        draw_particle_layer(LAYER_SPECKS, 4200, 2048, 1024, 1.0f);
        draw_particle_layer(LAYER_BUBBLES, 540, 2048, 1024, 1.0f);
    }
    switch (air->weather) {
        case SCENE_WEATHER_RAIN:
            draw_particle_layer(LAYER_RAIN_MIST, 46 * amount, 4096, 1024, 1.0f);
            draw_particle_layer(LAYER_RAIN, 5200 * amount, 4096, 2048, 1.0f);
            draw_particle_layer(LAYER_RAIN, 7500 * amount, 2048, 1024, 1.0f);
            draw_particle_layer(LAYER_RAIN_SPLASH, 9600 * amount, 2048, 1024, 1.0f);
            break;
        case SCENE_WEATHER_SNOW:
            draw_particle_layer(LAYER_SNOW, 9500 * amount, 8192, 4096, 1.0f);
            draw_particle_layer(LAYER_DRIFT, 760, 4096, 1024, 0.28f + 0.72f * blow * blow);
            draw_particle_layer(LAYER_SNOW, 11000 * amount, 2048, 1024, 1.0f);
            break;
        case SCENE_WEATHER_SAND:
            draw_particle_layer(LAYER_DUST, 70, 4096, 1024, amount);
            draw_particle_layer(LAYER_DRIFT, 620, 4096, 1024, 0.35f + 0.65f * amount);
            draw_particle_layer(LAYER_SAND, 9000 * amount, 2048, 1024, 1.0f);
            break;
        case SCENE_WEATHER_EMBERS:
            draw_particle_layer(LAYER_EMBERS, 5600 * amount, 4096, 2048, 1.0f);
            draw_particle_layer(LAYER_EMBERS, 1600 * amount, 2048, 1024, 1.0f);
            draw_particle_layer(LAYER_DRIFT, 260 * amount, 4096, 1024, 0.35f + 0.45f * amount);
            break;
        case SCENE_WEATHER_SKY:
            draw_particle_layer(LAYER_WIND, 190 * amount, 4096, 2048, 1.0f);
            draw_particle_layer(LAYER_DUST, 26, 4096, 2048, 0.55f);
            break;
        case SCENE_WEATHER_CAVE:
            // Drifting luminous cavern spores/dust motes (+ sparse ceiling water drips in wet caverns only!)
            draw_particle_layer(LAYER_POLLEN, 460 * amount, 2048, 1024, 0.75f);
            if (air->tint[0] < 0.80f) {
                draw_particle_layer(LAYER_RAIN, 72 * amount, 2048, 1024, 0.55f);
                draw_particle_layer(LAYER_RAIN_SPLASH, 95 * amount, 2048, 1024, 0.55f);
            }
            break;
    }
    if (air->num_leaves > 0 && !scene->underwater) {
        draw_particle_layer(LAYER_LEAVES, air->num_leaves, 4096, 1024, 1.0f);
    }
    if (configWind && air->leaves > 0.0f && air->gust > 0.08f && !scene->underwater && air->weather != SCENE_WEATHER_SKY) {
        draw_particle_layer(LAYER_WIND, 55.0f * air->gust, 2600, 900, fminf(air->gust * 0.85f, 0.85f));
    }
    if (air->leaves > 0.0f) {
        draw_particle_layer(LAYER_POLLEN, 700, 2048, 1024, (1.0f - scene->wetness) * fminf(air->leaves * 2.0f, 1.0f));
    }
    for (int i = 0; i < MAX_PARTICLE_BURSTS; i++) {
        if (air->bursts[i].strength > 0.0f && air->time - air->bursts[i].start < 2.4f) {
            draw_particle_layer(LAYER_BURSTS, MAX_PARTICLE_BURSTS * 72, 2048, 1024, 1.0f);
            break;
        }
    }
}
