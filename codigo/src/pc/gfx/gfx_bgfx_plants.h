// Part of gfx_bgfx.c: grass, railings and trees, which take the place of flat images. The same as in gfx_metal.m.

/* Grass */

#define MAX_POUNDS 4
_Static_assert(MAX_FLAT_TRACKS == 10, "also in shaders/plants.sh");
#define BLADES_PER_TUFT 3
#define VERTICES_PER_BLADE 5
#define FLOWER_VERTICES 32
#define FLOWER_INDICES (12 + 45 + 12)

// Shaders only get floats for each copy, so what is small is packed: see unpacked() in shaders/plants.sh
struct PackedTuft {
    float position[3], rank;
    float random, shade, fog_lean, push;
};

struct Shape {
    bgfx_vertex_buffer_handle_t vertices;
    bgfx_index_buffer_handle_t indices;
    uint32_t num_indices;
};

static struct {
    bgfx_vertex_layout_t layout, tree_layout;
    struct Shape blades, flower, rock, railing;
    bgfx_program_handle_t grass_program, flower_program, railing_program, tree_program, tree_shadow_program;
    bgfx_uniform_handle_t grass, pounds, tracks, tints, tree, leaves_uniform, bark, bark_relief;
    bgfx_texture_handle_t leaves; // One image for each kind
    bool has_leaves;
} sPlants;

static struct Shape new_shape(const float (*vertices)[4], int num_vertices, const uint16_t *indices, int num_indices) {
    return (struct Shape) { bgfx_create_vertex_buffer(bgfx_copy(vertices, num_vertices * sizeof(*vertices)), &sPlants.layout, BGFX_BUFFER_NONE),
                            bgfx_create_index_buffer(bgfx_copy(indices, num_indices * sizeof(*indices)), BGFX_BUFFER_NONE), num_indices };
}

// Appends a sculpted angular boulder/stone with faceted ridges and a flattened seated base
static void add_rock_chunk(float (*verts)[4], int *nv, uint16_t *idx, int *ni,
                           float cx, float cy, float cz, float rx, float ry, float rz,
                           float seed, float part) {
    static const float raw[12][3] = {
        { -0.525731f,  0.850651f,  0.000000f }, {  0.525731f,  0.850651f,  0.000000f },
        { -0.525731f, -0.850651f,  0.000000f }, {  0.525731f, -0.850651f,  0.000000f },
        {  0.000000f, -0.525731f,  0.850651f }, {  0.000000f,  0.525731f,  0.850651f },
        {  0.000000f, -0.525731f, -0.850651f }, {  0.000000f,  0.525731f, -0.850651f },
        {  0.850651f,  0.000000f, -0.525731f }, {  0.850651f,  0.000000f,  0.525731f },
        { -0.850651f,  0.000000f, -0.525731f }, { -0.850651f,  0.000000f,  0.525731f },
    };
    static const uint16_t faces[20][3] = {
        { 0, 11, 5 }, { 0, 5, 1 }, { 0, 1, 7 }, { 0, 7, 10 }, { 0, 10, 11 },
        { 1, 5, 9 }, { 5, 11, 4 }, { 11, 10, 2 }, { 10, 7, 6 }, { 7, 1, 8 },
        { 3, 9, 4 }, { 3, 4, 2 }, { 3, 2, 6 }, { 3, 6, 8 }, { 3, 8, 9 },
        { 4, 9, 5 }, { 2, 4, 11 }, { 6, 2, 10 }, { 8, 6, 7 }, { 9, 8, 1 },
    };
    const uint16_t base = (uint16_t) *nv;
    for (int i = 0; i < 12; i++) {
        float vx = raw[i][0], vy = raw[i][1], vz = raw[i][2];
        // Sculpted angular fracture & broad seated skirt (less spherical, more natural rock)
        float facet = 0.84f + 0.24f * sinf((float) i * 2.17f + seed) + 0.14f * cosf((float) i * 3.71f - seed * 1.3f);
        float skirt = vy < 0.0f ? 1.16f : (1.0f - 0.18f * vy);
        float fy = vy < -0.35f ? (-0.35f + (vy + 0.35f) * 0.45f) : (vy > 0.55f ? (0.55f + (vy - 0.55f) * 0.62f) : vy);
        verts[*nv][0] = cx + vx * rx * facet * skirt;
        verts[*nv][1] = cy + fy * ry * (0.88f + 0.18f * facet);
        verts[*nv][2] = cz + vz * rz * facet * skirt;
        verts[*nv][3] = part;
        (*nv)++;
    }
    for (int i = 0; i < 20; i++) {
        idx[(*ni)++] = base + faces[i][0];
        idx[(*ni)++] = base + faces[i][1];
        idx[(*ni)++] = base + faces[i][2];
    }
}

static void init_grass(enum Renderer renderer) {
    static const uint16_t blade[9] = { 0, 1, 2, 2, 1, 3, 2, 3, 4 };
    float vertices[FLOWER_VERTICES][4] = { { 0 } };
    uint16_t indices[FLOWER_INDICES];

    bgfx_vertex_layout_begin(&sPlants.layout, bgfx_get_renderer_type());
    bgfx_vertex_layout_add(&sPlants.layout, BGFX_ATTRIB_POSITION, 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
    bgfx_vertex_layout_end(&sPlants.layout);

    for (int i = 0; i < BLADES_PER_TUFT * VERTICES_PER_BLADE; i++) {
        const int k = i % VERTICES_PER_BLADE;
        vertices[i][0] = i / VERTICES_PER_BLADE;
        vertices[i][1] = k < 2 ? 0.0f : k < 4 ? 0.55f : 1.0f;
        vertices[i][2] = k == 4 ? 0.0f : k % 2 == 0 ? -1.0f : 1.0f;
    }
    for (int i = 0; i < 9 * BLADES_PER_TUFT; i++) {
        indices[i] = blade[i % 9] + i / 9 * VERTICES_PER_BLADE;
    }
    sPlants.blades = new_shape(vertices, BLADES_PER_TUFT * VERTICES_PER_BLADE, indices, 9 * BLADES_PER_TUFT);

    static const uint16_t stem[12] = { 0, 1, 2, 2, 1, 3, 4, 5, 6, 7, 8, 9 };
    int n = 12;
    memcpy(indices, stem, sizeof(stem));
    for (int i = 0; i < 15; i++) {
        indices[n++] = 25, indices[n++] = 10 + i, indices[n++] = 10 + (i + 1) % 15;
    }
    for (int i = 1; i < 5; i++) {
        indices[n++] = 26, indices[n++] = 26 + i, indices[n++] = 27 + i;
    }
    for (int i = 0; i < FLOWER_VERTICES; i++) {
        vertices[i][0] = i;
        vertices[i][1] = vertices[i][2] = vertices[i][3] = 0.0f;
    }
    sPlants.flower = new_shape(vertices, FLOWER_VERTICES, indices, FLOWER_INDICES);

    // Sculpted 3D angular multi-stone boulder, stepping-slab & pebble cluster mesh (3 faceted stones, deeply seated)
    {
        float rv[3 * 12][4];
        uint16_t ri[3 * 60];
        int nv = 0, ni = 0;
        add_rock_chunk(rv, &nv, ri, &ni,  0.00f, 0.34f,  0.00f, 0.74f, 0.48f, 0.66f, 0.7f, 10.0f);
        add_rock_chunk(rv, &nv, ri, &ni,  0.68f, 0.22f,  0.24f, 0.48f, 0.32f, 0.42f, 2.9f, 11.0f);
        add_rock_chunk(rv, &nv, ri, &ni, -0.60f, 0.14f,  0.44f, 0.34f, 0.22f, 0.30f, 5.1f, 12.0f);
        sPlants.rock = new_shape(rv, nv, ri, ni);
    }

    sPlants.grass_program = new_program(SHADER(vs_grass), SHADER(fs_plain));
    sPlants.flower_program = new_program(SHADER(vs_flower), SHADER(fs_plain));
    sPlants.grass = new_uniform("u_grass", 5);
    sPlants.pounds = new_uniform("u_pounds", MAX_POUNDS);
    sPlants.tracks = new_uniform("u_tracks", 2 * MAX_FLAT_TRACKS);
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

static void submit_plants(bgfx_program_handle_t program) {
    bgfx_set_scissor(sDrawScissor[0], sDrawScissor[1], sDrawScissor[2], sDrawScissor[3]);
    bgfx_submit(sView, program, 0, BGFX_DISCARD_ALL);
}

#define SOLID_STATE (WRITE_COLOR | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_MSAA)

// Draws a shape many times. The data for each copy has a multiple of 16 bytes. Returns how many fitted into the memory of this frame.
static uint32_t set_copies(const struct Shape *shape, const void *data, uint32_t count, uint16_t size, uint32_t num_indices) {
    bgfx_instance_data_buffer_t copies;
    const uint32_t room = bgfx_get_avail_instance_data_buffer(count, size);
    if (count > room) {
        count = room;
    }
    if (count > 0) {
        bgfx_alloc_instance_data_buffer(&copies, count, size);
        memcpy(copies.data, data, (size_t) count * size);
        bgfx_set_instance_data_buffer(&copies, 0, count);
        bgfx_set_vertex_buffer(0, shape->vertices, 0, UINT32_MAX);
        bgfx_set_index_buffer(shape->indices, 0, num_indices);
        bgfx_set_state(SOLID_STATE, 0);
        set_scene_uniforms();
    }
    return count;
}

static struct PackedTuft *sTufts;
static uint32_t sNumTufts, sMaxTufts;

static bool pack_tufts(const struct GrassTuft *tufts, size_t count) {
    if (sNumTufts + count > sMaxTufts) {
        const uint32_t size = 2 * (sNumTufts + count);
        struct PackedTuft *larger = realloc(sTufts, size * sizeof(*sTufts));
        if (larger == NULL) {
            return false;
        }
        sTufts = larger;
        sMaxTufts = size;
    }
    for (size_t i = 0; i < count; i++) {
        const struct GrassTuft *t = &tufts[i];
        struct PackedTuft *p = &sTufts[sNumTufts++];
        memcpy(p->position, t->position, sizeof(p->position));
        p->rank = t->rank;
        p->random = t->random;
        p->shade = t->shade[0] * 65536 + t->shade[1] * 256 + t->shade[2];
        p->fog_lean = t->shade[3] * 65536 + (t->lean[0] + 128) * 256 + t->lean[1] + 128;
        p->push = (t->lean[2] + 128) * 256 + t->lean[3] + 128;
    }
    return true;
}

// The material that gives grass its color, or NULL for the average of the original texture
static struct HdMaterial *grass_photo(const struct Texture *texture) {
    struct HdMaterial *material = texture->overgrown != NULL ? texture->overgrown : texture->material;
    return texture->lawn < 2 && material != NULL && material->mode < 3 && hd_material_ready(material) ? material : NULL;
}

static void set_grass_uniforms(const float *vertex, float spacing, float full, float range, int detail_mode) {
    const struct SceneEffects *scene = &gSceneEffects;
    const struct Texture *texture = &sTextures[sSelected[0]];
    const struct HdMaterial *material = grass_photo(texture);
    float u[5][4] = { { 0 } }, pounds[MAX_POUNDS][4] = { { 0 } };

    if (texture->lawn >= 2) {
        // Leaves between the flowers
        const float green[3] = { 0.22f, 0.52f, 0.08f }, leaves[3] = { 0.20f, 0.66f, 0.07f };
        memcpy(u[0], texture->lawn == 3 ? leaves : green, sizeof(green));
    } else {
        memcpy(u[0], material != NULL ? material->parts[0].tint : texture->average, 3 * sizeof(float));
    }
    u[0][3] = material != NULL ? material->colors[0]->mips : 0; // The last one is a single color
    if (sProgram->cc.opt_fog) {
        memcpy(u[1], vertex + 6, 3 * sizeof(float));
    }
    u[1][3] = spacing;
    u[3][0] = full;
    u[3][1] = range;
    u[3][2] = scene->flowers;
    u[3][3] = scene->droop;
    u[4][0] = (float) detail_mode;
    u[4][1] = scene->num_flat_tracks;
    u[4][2] = scene->open_sky && sScene.caster == 0 ? scene->mud : 0.0f;
    u[4][3] = scene->chosen_pools;
    if (u[4][2] > 0.0f) {
        set_pools();
    }
    memcpy(u[2], sGrassPlace, sizeof(u[2]));
    for (int i = scene->num_prints - 1, n = 0; i >= 0; i--) {
        const struct ScenePrint *print = &scene->prints[i];
        if (print->kind >= PRINT_ROUND && print->kind < PRINT_SLIDE) {
            // The strongest are the newest
            int weakest = n < MAX_POUNDS ? n++ : 0;
            for (int j = 0; n == MAX_POUNDS && j < MAX_POUNDS; j++) {
                weakest = pounds[j][3] < pounds[weakest][3] ? j : weakest;
            }
            if (print->strength > pounds[weakest][3]) {
                memcpy(pounds[weakest], print->position, sizeof(print->position));
                pounds[weakest][3] = print->strength;
            }
        }
    }
    bgfx_set_uniform(sPlants.grass, u, 5);
    bgfx_set_uniform(sPlants.pounds, pounds, MAX_POUNDS);
    bgfx_set_uniform(sPlants.tracks, scene->flat_tracks, 2 * MAX_FLAT_TRACKS);
    bgfx_set_texture(0, sTexUniforms[0], material != NULL ? material->colors[0]->handle : sTextures[0].handle, 0);
}

static void submit_tufts(const float *vertex, float spacing, float full, float range, bool flowers, int detail_mode) {
    const struct Shape *shape = !flowers ? &sPlants.blades
                              : detail_mode >= 20 ? &sPlants.rock
                              : &sPlants.flower;
    if (sNumTufts > 0 && set_copies(shape, sTufts, sNumTufts, sizeof(*sTufts), shape->num_indices) > 0) {
        set_grass_uniforms(vertex, spacing, full, range, detail_mode);
        submit_plants(flowers ? sPlants.flower_program : sPlants.grass_program);
    }
    sNumTufts = 0;
}

// Lets grass, sculpted 3D rocks and flowers grow on the triangles that were just drawn
static void draw_grass(const float *vertices, size_t num_floats, size_t num_triangles, bool flowers, int detail_mode) {
    const struct SceneEffects *scene = &gSceneEffects;
    const struct CCFeatures *cc = &sProgram->cc;
    const size_t fog = 6, inputs = cc->opt_fog ? 10 : 6, surface = num_floats - SURFACE_FLOATS;
    const bool is_rock_pass = flowers && detail_mode >= 20;
    const float base_sp = configGrass == 1 ? 8.5f : 6.5f;
    const float spacing = is_rock_pass ? 76.0f
                        : base_sp * (detail_mode == 2 ? 2.6f : detail_mode == 1 ? 2.2f : flowers ? 1.15f : 1.0f);
    const float full = flowers ? PROP_FULL : GRASS_FULL;
    const float range = flowers ? PROP_RANGE : GRASS_RANGE;
    const bool sides = sTextures[sSelected[0]].lawn == 3;

    grass_begin((float) sSceneWidth / sSceneHeight, spacing, full, range);
    sNumTufts = 0;
    for (size_t i = 0; i < num_triangles; i++) {
        const float *v = vertices + 3 * i * num_floats;
        float corners[3][3], shades[3][4], turn[2];
        // Where it is and how it is turned follows from how it sees the camera and the sun
        const float *camera = v + surface + 9, *sun = v + surface + 12;
        if (fabsf(sun[1] - scene->day.light_from[1]) > 0.02f) {
            continue; // Tilted
        }
        turn_of(sun, scene->day.light_from, turn);
        const float c = turn[0], s = turn[1];
        const float origin[3] = { scene->camera[0] - (c * camera[0] + s * camera[2]), scene->camera[1] - camera[1],
                                  scene->camera[2] - (c * camera[2] - s * camera[0]) };
        for (int j = 0; j < 3; j++, v += num_floats) {
            const float *p = v + surface;
            corners[j][0] = origin[0] + c * p[0] + s * p[2];
            corners[j][1] = origin[1] + p[1];
            corners[j][2] = origin[2] + c * p[2] - s * p[0];
            for (int k = 0; k < 3; k++) {
                shades[j][k] = cc->num_inputs > 0 ? v[inputs + k] : 1.0f;
            }
            shades[j][3] = cc->opt_fog ? v[fog + 3] : 0.0f;
        }
        size_t count;
        const struct GrassTuft *tufts = sides ? grass_on_side(origin, corners, shades, &count)
                                              : grass_on_triangle(origin, turn, corners, shades, &count);
        if (detail_mode == 1) {
            count = grass_keep_meadows(count);
        } else if (detail_mode == 2) {
            count = grass_keep_wild_details(count);
        } else if (is_rock_pass) {
            count = grass_keep_rocks(count, scene->chosen_pools, detail_mode >= 23);
        }
        if (count == 0) {
            continue;
        }
        const float place[4] = { origin[0], origin[2], c, s };
        if (memcmp(place, sGrassPlace, sizeof(place)) != 0) {
            submit_tufts(vertices, spacing, full, range, flowers, detail_mode); // Those of another object
            memcpy(sGrassPlace, place, sizeof(place));
        }
        if (!pack_tufts(tufts, count)) {
            break;
        }
    }
    submit_tufts(vertices, spacing, full, range, flowers, detail_mode);
}

/* Railings. The original is a flat image of posts under a handrail. */

#define POST_RINGS 19
#define BEAM_RINGS 6
#define RAILING_SIDES 16
#define MAX_RAILING_PARTS 2048

enum RailingShape { SHAPE_POST, SHAPE_HANDRAIL, SHAPE_CURB };
struct RailingPart {
    float from[3], height; // Of the whole railing
    float to[3], shape;    // The other end, or the direction of the railing for posts
    float shade[4];
};

static void init_railings(enum Renderer renderer) {
    float vertices[POST_RINGS * (RAILING_SIDES + 1)][4];
    uint16_t indices[(POST_RINGS - 1) * RAILING_SIDES * 6]; // The beams use the first rings
    int n = 0;
    for (int i = 0; i < POST_RINGS * (RAILING_SIDES + 1); i++) {
        const float vertex[4] = { i / (RAILING_SIDES + 1), i % (RAILING_SIDES + 1), 0.0f, 1.0f };
        memcpy(vertices[i], vertex, sizeof(vertex));
    }
    for (int ring = 0; ring < POST_RINGS - 1; ring++) {
        for (int side = 0; side < RAILING_SIDES; side++) {
            const uint16_t a = ring * (RAILING_SIDES + 1) + side, b = a + RAILING_SIDES + 1;
            const uint16_t quad[6] = { a, a + 1, b, b, a + 1, b + 1 };
            memcpy(&indices[n], quad, sizeof(quad));
            n += 6;
        }
    }
    sPlants.railing = new_shape(vertices, POST_RINGS * (RAILING_SIDES + 1), indices, n);
    sPlants.railing_program = new_program(SHADER(vs_railing), SHADER(fs_railing));
    sPlants.tints = new_uniform("u_tints", 2);
}

// Returns false when the original image must be drawn
static bool draw_railings(const float *vertices, size_t num_floats, size_t num_triangles) {
    static struct RailingPart posts[MAX_RAILING_PARTS], beams[MAX_RAILING_PARTS];
    const struct SceneEffects *scene = &gSceneEffects;
    const struct CCFeatures *cc = &sProgram->cc;
    struct HdMaterial *material = sTextures[sSelected[0]].overgrown;
    if (material == NULL || material->mode != 2 || configRelief == 0 || !hd_material_ready(material)) {
        return false;
    }
    const size_t inputs = cc->opt_fog ? 10 : 6, surface = num_floats - SURFACE_FLOATS;
    int num_posts = 0, num_beams = 0;

    for (size_t i = 0; i < num_triangles; i++) {
        const float *v = vertices + 3 * i * num_floats;
        const float *sun = v + surface + 12, *camera = v + surface + 9;
        float turn[2];
        if (fabsf(sun[1] - scene->day.light_from[1]) > 0.02f) {
            return false; // Tilted
        }
        turn_of(sun, scene->day.light_from, turn);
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
        const float det = (u[1] - u[0]) * (w[2] - w[0]) - (u[2] - u[0]) * (w[1] - w[0]);
        if (fabsf(det) < 1e-4f) {
            continue;
        }
        float per_u[3], per_w[3], from[3], to[3], length = 0.0f;
        for (int k = 0; k < 3; k++) {
            const float a = p[1][k] - p[0][k], b = p[2][k] - p[0][k];
            per_u[k] = (a * (w[2] - w[0]) - b * (w[1] - w[0])) / det;
            per_w[k] = (b * (u[1] - u[0]) - a * (u[2] - u[0])) / det;
            from[k] = p[0][k] + per_u[k] * (lo_u - u[0]) + per_w[k] * (hi_w - w[0]);
            to[k] = from[k] + per_u[k] * (hi_u - lo_u);
            length += (to[k] - from[k]) * (to[k] - from[k]);
        }
        const float height = -per_w[1] * (hi_w - lo_w);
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
        for (int k = 0; k < 3 && cc->num_inputs > 0; k++) {
            part.shade[k] = v[inputs + k];
        }
        if (num_beams + 2 > MAX_RAILING_PARTS) {
            break;
        }
        beams[num_beams++] = part;
        part.shape = SHAPE_CURB;
        beams[num_beams++] = part;

        // Two posts for each repetition of the image
        const float flat = hypotf(to[0] - from[0], to[2] - from[2]);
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

    float tints[2][4];
    for (int i = 0; i < 2; i++) {
        memcpy(tints[i], material->parts[i].tint, sizeof(material->parts[i].tint));
        tints[i][3] = material->parts[i].gloss;
    }
    for (int i = 0; i < 2; i++) {
        const uint32_t count = i == 0 ? num_beams : num_posts;
        const uint32_t num_indices = ((i == 0 ? BEAM_RINGS : POST_RINGS) - 1) * RAILING_SIDES * 6;
        if (count == 0 || set_copies(&sPlants.railing, i == 0 ? beams : posts, count, sizeof(struct RailingPart), num_indices) == 0) {
            continue;
        }
        bgfx_set_uniform(sPlants.tints, tints, 2);
        bgfx_set_texture(0, sTexUniforms[0], material->colors[0]->handle, SMOOTH_FILTER);
        bgfx_set_texture(1, sTexUniforms[1], material->colors[1]->handle, SMOOTH_FILTER);
        submit_plants(sPlants.railing_program);
    }
    return true;
}

/* Trees */

_Static_assert(sizeof(struct TreeVertex) == 20 * sizeof(float), "also in init_trees and shaders/vs_tree.sc");

static struct GpuTree {
    struct Shape shape;
    uint32_t num_wood_indices;
    bool ready;
} sTrees[TREE_KIND_PALM + 1][TREE_VARIANTS];

static void init_trees(enum Renderer renderer) {
    bgfx_vertex_layout_t *layout = &sPlants.tree_layout;
    bgfx_vertex_layout_begin(layout, bgfx_get_renderer_type());
    bgfx_vertex_layout_add(layout, BGFX_ATTRIB_POSITION, 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
    for (int i = 0; i < 4; i++) {
        bgfx_vertex_layout_add(layout, BGFX_ATTRIB_TEXCOORD1 + i, 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
    }
    bgfx_vertex_layout_end(layout);
    sPlants.tree_program = new_program(SHADER(vs_tree), SHADER(fs_tree));
    sPlants.tree_shadow_program = new_program(SHADER(vs_tree_shadow), SHADER(fs_tree_shadow));
    sPlants.tree = new_uniform("u_tree", 3);
    sPlants.leaves_uniform = new_uniform("s_leaves", 0);
    sPlants.bark = new_uniform("s_bark", 0);
    sPlants.bark_relief = new_uniform("s_bark_relief", 0);
    gCanDrawTrees = true;
}

// Half the size, in the same place
static void halve_image(uint8_t *pixels, int size) {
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

// Made when the first tree is seen
static void make_leaves(void) {
    uint32_t total = 0;
    for (int size = TREE_IMAGE_SIZE; size > 0; size /= 2) {
        total += 4 * size * size;
    }
    const bgfx_memory_t *memory = bgfx_alloc(TREE_IMAGES * total);
    uint8_t *pixels = malloc(TREE_IMAGE_SIZE * TREE_IMAGE_SIZE * 4), *out = memory->data;
    for (int image = 0; image < TREE_IMAGES; image++) {
        tree_image(image, pixels);
        float wanted = 0.0f;
        for (int size = TREE_IMAGE_SIZE; size > 0; size /= 2) {
            // Leaves must not get thinner when they are far away, so as much as before stays above one half
            int counts[256] = { 0 }, limit = 128, sum = 0;
            for (int i = 0; i < size * size; i++) {
                counts[pixels[4 * i + 3]]++;
            }
            if (size == TREE_IMAGE_SIZE) {
                for (int a = 128; a < 256; a++) {
                    wanted += counts[a];
                }
                wanted /= size * size;
            } else {
                limit = 255;
                while (limit > 1 && (sum += counts[limit]) < wanted * size * size) {
                    limit--;
                }
            }
            for (int i = 0; i < size * size; i++, out += 4) {
                memcpy(out, &pixels[4 * i], 3);
                out[3] = fminf(pixels[4 * i + 3] * 128.0f / limit, 255.0f);
            }
            halve_image(pixels, size);
        }
    }
    free(pixels);
    sPlants.leaves = bgfx_create_texture_2d(TREE_IMAGE_SIZE, TREE_IMAGE_SIZE, true, TREE_IMAGES, BGFX_TEXTURE_FORMAT_RGBA8, SCREEN_FLAGS, memory, 0);
    sPlants.has_leaves = true;
}

static const struct GpuTree *gpu_tree(int kind, int variant) {
    kind = kind == TREE_KIND_SNOWY_FIR ? TREE_KIND_FIR : kind;
    struct GpuTree *t = &sTrees[kind][variant];
    if (!t->ready) {
        struct TreeMesh mesh;
        tree_mesh(kind, variant, &mesh);
        t->shape.vertices = bgfx_create_vertex_buffer(bgfx_copy(mesh.vertices, mesh.num_vertices * sizeof(struct TreeVertex)), &sPlants.tree_layout, BGFX_BUFFER_NONE);
        t->shape.indices = bgfx_create_index_buffer(bgfx_copy(mesh.indices, mesh.num_indices * sizeof(uint32_t)), BGFX_BUFFER_INDEX32);
        t->shape.num_indices = mesh.num_indices;
        t->num_wood_indices = mesh.num_wood_indices;
        t->ready = true;
        free(mesh.vertices);
        free(mesh.indices);
    }
    return t;
}

// Sets the shape and what depends on the tree
static void set_tree(const struct SceneTree *tree, float detail, float opacity, bool photo, float clear) {
    const struct SceneEffects *scene = &gSceneEffects;
    // Always the same for each place
    uint32_t seed = (uint32_t) lroundf(tree->position[0]) * 73856093u ^ (uint32_t) lroundf(tree->position[2]) * 19349663u;
    seed ^= seed >> 13, seed *= 0x5bd1e995u, seed ^= seed >> 15;
    const struct GpuTree *t = gpu_tree(tree->kind, seed % TREE_VARIANTS);
    detail = tree->kind == TREE_KIND_PALM ? 1.0f : detail;
    const uint32_t leaves = (t->shape.num_indices - t->num_wood_indices) * fminf(detail + 0.01f, 1.0f);
    const float u[3][4] = {
        { tree->position[0], tree->position[1], tree->position[2], tree->scale },
        { (seed >> 8) % 628 / 100.0f, tree->kind == TREE_KIND_SNOWY_FIR ? fmaxf(scene->snow, 0.6f) : scene->snow, scene->dust, detail },
        { opacity, tree->kind, photo, clear },
    };
    bgfx_set_uniform(sPlants.tree, u, 3);
    set_scene_uniforms();
    bgfx_set_vertex_buffer(0, t->shape.vertices, 0, UINT32_MAX);
    bgfx_set_index_buffer(t->shape.indices, 0, t->num_wood_indices + leaves / 3 * 3);
    bgfx_set_texture(0, sPlants.leaves_uniform, sPlants.leaves, SCREEN_FLAGS);
}

static void gfx_bgfx_draw_tree(int index) {
    const struct SceneEffects *scene = &gSceneEffects;
    if (!sInScene || !scene->valid || index >= scene->num_trees || !prepare_view()) {
        return;
    }
    const struct SceneTree *tree = &scene->trees[index];
    if (!sPlants.has_leaves) {
        make_leaves();
    }
    float distance = 0.0f;
    for (int a = 0; a < 3; a++) {
        distance += (scene->camera[a] - tree->position[a]) * (scene->camera[a] - tree->position[a]);
    }
    distance = sqrtf(distance) * scene->tan_half_fov / 0.41f / fmaxf(tree->scale, 0.1f);
    struct HdMaterial *bark = hd_textures_photo("bark_brown_02");
    const bool photo = bark != NULL && hd_material_ready(bark);
    set_tree(tree, fminf(fmaxf(3400.0f / fmaxf(distance, 1.0f), 0.45f), 1.0f), 0.0f, photo, 78.0f);
    bgfx_set_texture(1, sPlants.bark, photo ? bark->colors[0]->handle : sTextures[0].handle, SMOOTH_FILTER);
    bgfx_set_texture(2, sPlants.bark_relief, photo ? bark->reliefs[0]->handle : sTextures[0].handle, SMOOTH_FILTER);
    // The shader says how much of a pixel is covered in the alpha, but what stays there is 0: trees are like casters
    bgfx_set_state(SOLID_STATE | (sScene.samples > 1 ? BGFX_STATE_BLEND_ALPHA_TO_COVERAGE : 0)
        | BGFX_STATE_BLEND_FUNC_SEPARATE(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_ZERO), 0);
    submit_plants(sPlants.tree_program);
}

// How dark the shadow of a tree is, which fades at the edge of the shadow map
static float tree_shadow_opacity(const struct SceneTree *tree) {
    const float *center = gSceneEffects.shadow_center;
    const float far = fmaxf(fabsf(tree->position[0] - center[0]), fabsf(tree->position[2] - center[2]));
    return configShadows ? 0.85f * fminf(fmaxf((SHADOW_AREA + 100.0f - far) / 350.0f, 0.0f), 1.0f) : 0.0f;
}

static bool trees_have_shadows(void) {
    for (int i = 0; i < gSceneEffects.num_trees && sPlants.has_leaves; i++) {
        if (tree_shadow_opacity(&gSceneEffects.trees[i]) > 0.0f) {
            return true;
        }
    }
    return false;
}

static void draw_tree_shadows(void) {
    for (int i = 0; i < gSceneEffects.num_trees && sPlants.has_leaves; i++) {
        const float opacity = tree_shadow_opacity(&gSceneEffects.trees[i]);
        if (opacity > 0.0f) {
            set_tree(&gSceneEffects.trees[i], 0.6f, opacity, false, 0.0f);
            bgfx_set_state(WRITE_COLOR | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS, 0);
            bgfx_submit(sView, sPlants.tree_shadow_program, 0, BGFX_DISCARD_ALL);
        }
    }
}

// Leaves out the round shadows painted below trees that have a real one, and returns how many triangles are left
static size_t without_tree_shadows(float *vertices, size_t num_floats, size_t num_triangles) {
    const struct SceneEffects *scene = &gSceneEffects;
    const float aspect = (float) sSceneWidth / sSceneHeight;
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
