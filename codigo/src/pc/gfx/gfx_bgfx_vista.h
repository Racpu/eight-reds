// Part of gfx_bgfx.c: True 3D "World Beyond" Mushroom Kingdom distant scenery
// (iconic Mario hills, Toad Town mushroom houses, distant castle watchtowers, floating sky islands
// with waterfalls, desert pyramids, snow chalets, striped hot-air balloons & wooden sky airships).

#define MAX_VISTA_INSTANCES 128

enum VistaMeshId {
    VISTA_MESH_HILL = 0,
    VISTA_MESH_TOAD_HOUSE,
    VISTA_MESH_TOWER,
    VISTA_MESH_ISLAND,
    VISTA_MESH_PYRAMID,
    VISTA_MESH_BALLOON,
    VISTA_MESH_AIRSHIP,
    NUM_VISTA_MESHES,
};

struct VistaVertex {
    float pos[4];  // x, y, z, partId
    float norm[4]; // nx, ny, nz, 0
};

struct VistaInstance {
    float pos_scale[4];  // x, y, z, scaleXZ
    float shape[4];      // scaleY, yaw, bobAmp, bobPhase
    float primary[4];    // r, g, b, materialKind
    float accent[4];     // r, g, b, extra
};

struct VistaMesh {
    bgfx_vertex_buffer_handle_t vb;
    bgfx_index_buffer_handle_t ib;
    uint32_t num_indices;
};

static struct {
    bgfx_vertex_layout_t layout;
    bgfx_program_handle_t program;
    bgfx_uniform_handle_t uniform;
    struct VistaMesh meshes[NUM_VISTA_MESHES];
    bool ready;
} sVista;

// Scratch builder for procedural 3D meshes at startup
struct VistaBuilder {
    struct VistaVertex *v;
    uint16_t *i;
    int nv, ni;
    int max_v, max_i;
};

static void vb_push_v(struct VistaBuilder *b, float x, float y, float z, float nx, float ny, float nz, float part) {
    if (b->nv >= b->max_v) {
        return;
    }
    float len = sqrtf(nx * nx + ny * ny + nz * nz);
    if (len > 1e-5f) {
        nx /= len, ny /= len, nz /= len;
    } else {
        nx = 0.0f, ny = 1.0f, nz = 0.0f;
    }
    b->v[b->nv++] = (struct VistaVertex) {
        .pos = { x, y, z, part },
        .norm = { nx, ny, nz, 0.0f },
    };
}

static void vb_tri(struct VistaBuilder *b, uint16_t a, uint16_t c, uint16_t d) {
    if (b->ni + 3 > b->max_i) {
        return;
    }
    b->i[b->ni++] = a;
    b->i[b->ni++] = c;
    b->i[b->ni++] = d;
}

// Adds a smooth surface of revolution around Y (profile points (r[k], y[k]) from bottom to top)
static void vb_add_lathe(struct VistaBuilder *b, const float *r, const float *y, int rings, int segs,
                         float ox, float oy, float oz, float part) {
    const uint16_t base = (uint16_t) b->nv;
    for (int k = 0; k < rings; k++) {
        float dr = (k + 1 < rings ? r[k + 1] : r[k]) - (k > 0 ? r[k - 1] : r[k]);
        float dy = (k + 1 < rings ? y[k + 1] : y[k]) - (k > 0 ? y[k - 1] : y[k]);
        // Outward normal in (r, y) plane: (dy, -dr)
        float nr = dy, ny = -dr;
        if (k == rings - 1 && r[k] < 0.001f) {
            nr = 0.0f, ny = 1.0f;
        } else if (k == 0 && r[k] < 0.001f) {
            nr = 0.0f, ny = -1.0f;
        }
        for (int s = 0; s < segs; s++) {
            float a = (float) s * (6.2831853f / (float) segs);
            float ca = cosf(a), sa = sinf(a);
            vb_push_v(b, ox + r[k] * ca, oy + y[k], oz + r[k] * sa, nr * ca, ny, nr * sa, part);
        }
    }
    for (int k = 0; k < rings - 1; k++) {
        for (int s = 0; s < segs; s++) {
            int s2 = (s + 1) % segs;
            uint16_t v00 = base + (uint16_t) (k * segs + s);
            uint16_t v01 = base + (uint16_t) (k * segs + s2);
            uint16_t v10 = base + (uint16_t) ((k + 1) * segs + s);
            uint16_t v11 = base + (uint16_t) ((k + 1) * segs + s2);
            vb_tri(b, v00, v10, v11);
            vb_tri(b, v00, v11, v01);
        }
    }
}

// Adds an axis-aligned 3D box with clean outward face normals
static void vb_add_box(struct VistaBuilder *b, float cx, float cy, float cz, float hx, float hy, float hz, float part) {
    static const float faces[6][4][3] = {
        { { -1, -1,  1 }, {  1, -1,  1 }, {  1,  1,  1 }, { -1,  1,  1 } }, // +Z
        { {  1, -1, -1 }, { -1, -1, -1 }, { -1,  1, -1 }, {  1,  1, -1 } }, // -Z
        { {  1, -1,  1 }, {  1, -1, -1 }, {  1,  1, -1 }, {  1,  1,  1 } }, // +X
        { { -1, -1, -1 }, { -1, -1,  1 }, { -1,  1,  1 }, { -1,  1, -1 } }, // -X
        { { -1,  1,  1 }, {  1,  1,  1 }, {  1,  1, -1 }, { -1,  1, -1 } }, // +Y
        { { -1, -1, -1 }, {  1, -1, -1 }, {  1, -1,  1 }, { -1, -1,  1 } }, // -Y
    };
    static const float norms[6][3] = {
        { 0, 0, 1 }, { 0, 0, -1 }, { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 },
    };
    for (int f = 0; f < 6; f++) {
        uint16_t base = (uint16_t) b->nv;
        for (int k = 0; k < 4; k++) {
            vb_push_v(b, cx + faces[f][k][0] * hx, cy + faces[f][k][1] * hy, cz + faces[f][k][2] * hz,
                      norms[f][0], norms[f][1], norms[f][2], part);
        }
        vb_tri(b, base, base + 1, base + 2);
        vb_tri(b, base, base + 2, base + 3);
    }
}

// Adds a smooth ellipsoid/sphere puff (for stylized Mario tree crowns & clouds)
static void vb_add_puff(struct VistaBuilder *b, float cx, float cy, float cz, float rx, float ry, float rz, int segs, int rings, float part) {
    const uint16_t base = (uint16_t) b->nv;
    for (int k = 0; k <= rings; k++) {
        float phi = -1.5707963f + 3.1415926f * ((float) k / (float) rings);
        float cp = cosf(phi), sp = sinf(phi);
        for (int s = 0; s < segs; s++) {
            float a = (float) s * (6.2831853f / (float) segs);
            float ca = cosf(a), sa = sinf(a);
            vb_push_v(b, cx + rx * cp * ca, cy + ry * sp, cz + rz * cp * sa, cp * ca, sp, cp * sa, part);
        }
    }
    for (int k = 0; k < rings; k++) {
        for (int s = 0; s < segs; s++) {
            int s2 = (s + 1) % segs;
            uint16_t v00 = base + (uint16_t) (k * segs + s);
            uint16_t v01 = base + (uint16_t) (k * segs + s2);
            uint16_t v10 = base + (uint16_t) ((k + 1) * segs + s);
            uint16_t v11 = base + (uint16_t) ((k + 1) * segs + s2);
            vb_tri(b, v00, v10, v11);
            vb_tri(b, v00, v11, v01);
        }
    }
}

static struct VistaMesh finish_vista_mesh(struct VistaBuilder *b) {
    return (struct VistaMesh) {
        .vb = bgfx_create_vertex_buffer(bgfx_copy(b->v, b->nv * sizeof(*b->v)), &sVista.layout, BGFX_BUFFER_NONE),
        .ib = bgfx_create_index_buffer(bgfx_copy(b->i, b->ni * sizeof(*b->i)), BGFX_BUFFER_NONE),
        .num_indices = (uint32_t) b->ni,
    };
}

static void init_vista(enum Renderer renderer) {
    static struct VistaVertex verts[2400];
    static uint16_t inds[12000];
    struct VistaBuilder b = { verts, inds, 0, 0, 2400, 12000 };

    bgfx_vertex_layout_begin(&sVista.layout, bgfx_get_renderer_type());
    bgfx_vertex_layout_add(&sVista.layout, BGFX_ATTRIB_POSITION, 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
    bgfx_vertex_layout_add(&sVista.layout, BGFX_ATTRIB_NORMAL,   4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
    bgfx_vertex_layout_end(&sVista.layout);

    // 1. MESH_HILL: Iconic rounded Super Mario hill dome (plus 2 tiny stylized trees near its shoulder)
    {
        b.nv = b.ni = 0;
        const float hr[8] = { 1.05f, 0.96f, 0.82f, 0.68f, 0.54f, 0.38f, 0.20f, 0.0f };
        const float hy[8] = { -0.08f, 0.08f, 0.28f, 0.48f, 0.68f, 0.85f, 0.96f, 1.00f };
        vb_add_lathe(&b, hr, hy, 8, 20, 0.0f, 0.0f, 0.0f, 0.0f);
        // Subtle companion side knoll for organic Mario-world silhouette
        const float kr[5] = { 0.52f, 0.44f, 0.32f, 0.16f, 0.0f };
        const float ky[5] = { -0.06f, 0.12f, 0.32f, 0.48f, 0.54f };
        vb_add_lathe(&b, kr, ky, 5, 14, 0.62f, 0.0f, 0.20f, 0.0f);
        sVista.meshes[VISTA_MESH_HILL] = finish_vista_mesh(&b);
    }

    // 2. MESH_TOAD_HOUSE: Cozy Mushroom Kingdom Toad House (cream base, wood door, glowing windows, plump polka-dot cap, chimney)
    {
        b.nv = b.ni = 0;
        // Cylindrical tapered cream house wall (part 0)
        const float wr[4] = { 0.62f, 0.56f, 0.53f, 0.56f };
        const float wy[4] = { 0.00f, 0.08f, 0.48f, 0.54f };
        vb_add_lathe(&b, wr, wy, 4, 16, 0.0f, 0.0f, 0.0f, 0.0f);
        // Wooden arched door (part 1)
        vb_add_box(&b, 0.0f, 0.20f, 0.55f, 0.15f, 0.20f, 0.06f, 1.0f);
        // Glowing round/square windows on 3 sides (part 4)
        vb_add_box(&b,  0.46f, 0.30f,  0.32f, 0.09f, 0.10f, 0.09f, 4.0f);
        vb_add_box(&b, -0.46f, 0.30f,  0.32f, 0.09f, 0.10f, 0.09f, 4.0f);
        vb_add_box(&b,  0.54f, 0.30f, -0.14f, 0.08f, 0.10f, 0.09f, 4.0f);
        vb_add_box(&b, -0.54f, 0.30f, -0.14f, 0.08f, 0.10f, 0.09f, 4.0f);
        // Roof underside rim (part 1)
        const float ur[3] = { 0.52f, 0.84f, 0.94f };
        const float uy[3] = { 0.52f, 0.52f, 0.56f };
        vb_add_lathe(&b, ur, uy, 3, 18, 0.0f, 0.0f, 0.0f, 1.0f);
        // Plump hemispherical mushroom cap roof (part 2 -> shaded with crisp white polka dots!)
        const float cr[7] = { 0.94f, 1.00f, 0.95f, 0.80f, 0.56f, 0.28f, 0.0f };
        const float cy[7] = { 0.56f, 0.68f, 0.84f, 1.02f, 1.16f, 1.24f, 1.27f };
        vb_add_lathe(&b, cr, cy, 7, 20, 0.0f, 0.0f, 0.0f, 2.0f);
        // Cute little brick chimney on roof slope (part 3)
        vb_add_box(&b, 0.42f, 1.16f, -0.16f, 0.10f, 0.18f, 0.10f, 3.0f);
        sVista.meshes[VISTA_MESH_TOAD_HOUSE] = finish_vista_mesh(&b);
    }

    // 3. MESH_TOWER: Peach's Castle-style Distant Turret / Watchtower
    {
        b.nv = b.ni = 0;
        // White stone tower shaft & flared battlement collar (part 0)
        const float tr[6] = { 0.52f, 0.46f, 0.44f, 0.52f, 0.52f, 0.44f };
        const float ty[6] = { 0.00f, 0.10f, 0.92f, 0.96f, 1.06f, 1.06f };
        vb_add_lathe(&b, tr, ty, 6, 16, 0.0f, 0.0f, 0.0f, 0.0f);
        // Steep conical roof (part 1)
        const float rr[4] = { 0.56f, 0.40f, 0.18f, 0.0f };
        const float ry[4] = { 1.05f, 1.32f, 1.62f, 1.88f };
        vb_add_lathe(&b, rr, ry, 4, 16, 0.0f, 0.0f, 0.0f, 1.0f);
        // Golden spire & flagpole + pennant (part 2)
        vb_add_puff(&b, 0.0f, 1.92f, 0.0f, 0.08f, 0.09f, 0.08f, 8, 4, 2.0f);
        vb_add_box(&b, 0.16f, 2.04f, 0.0f, 0.16f, 0.06f, 0.015f, 2.0f);
        // Warm glowing arched windows on 4 sides (part 4)
        vb_add_box(&b,  0.0f,  0.72f,  0.45f, 0.09f, 0.14f, 0.04f, 4.0f);
        vb_add_box(&b,  0.0f,  0.72f, -0.45f, 0.09f, 0.14f, 0.04f, 4.0f);
        vb_add_box(&b,  0.45f, 0.72f,  0.0f,  0.04f, 0.14f, 0.09f, 4.0f);
        vb_add_box(&b, -0.45f, 0.72f,  0.0f,  0.04f, 0.14f, 0.09f, 4.0f);
        sVista.meshes[VISTA_MESH_TOWER] = finish_vista_mesh(&b);
    }

    // 4. MESH_ISLAND: 3D Floating Sky Island with rocky cone underside, lush grass cap, stylized Mario trees & waterfall!
    {
        b.nv = b.ni = 0;
        // Faceted tapering cliff rock underside (part 0)
        const float ir[6] = { 0.0f, 0.24f, 0.56f, 0.80f, 0.96f, 0.98f };
        const float iy[6] = { -1.15f, -0.85f, -0.52f, -0.22f, -0.04f, 0.04f };
        vb_add_lathe(&b, ir, iy, 6, 12, 0.0f, 0.0f, 0.0f, 0.0f);
        // Overhanging rounded grass/snow cap (part 1)
        const float gr[5] = { 0.98f, 1.06f, 0.96f, 0.58f, 0.0f };
        const float gy[5] = { 0.00f, 0.08f, 0.18f, 0.24f, 0.26f };
        vb_add_lathe(&b, gr, gy, 5, 16, 0.0f, 0.0f, 0.0f, 1.0f);
        // 3 stylized Mario trees perched on top of the floating island (part 3 trunk, part 2 round crown)
        const float tx[3] = { -0.34f, 0.28f, -0.05f };
        const float tz[3] = { -0.18f, 0.22f,  0.34f };
        const float ts[3] = {  1.05f, 0.88f,  0.76f };
        for (int t = 0; t < 3; t++) {
            vb_add_box(&b, tx[t], 0.36f, tz[t], 0.055f * ts[t], 0.16f * ts[t], 0.055f * ts[t], 3.0f);
            vb_add_puff(&b, tx[t], 0.56f + 0.06f * ts[t], tz[t], 0.22f * ts[t], 0.24f * ts[t], 0.22f * ts[t], 10, 6, 2.0f);
        }
        // Shimmering waterfall ribbon spilling off the front edge into the sky (part 6)
        vb_add_box(&b, 0.0f, -0.62f, 0.98f, 0.12f, 0.68f, 0.03f, 6.0f);
        sVista.meshes[VISTA_MESH_ISLAND] = finish_vista_mesh(&b);
    }

    // 5. MESH_PYRAMID: Monumental 4-sided Desert Pyramid with gleaming golden capstone
    {
        b.nv = b.ni = 0;
        // Main sandstone pyramid body (part 0)
        const float pr[3] = { 1.00f, 0.18f, 0.18f };
        const float py[3] = { -0.05f, 0.82f, 0.82f };
        vb_add_lathe(&b, pr, py, 3, 4, 0.0f, 0.0f, 0.0f, 0.0f);
        // Gleaming golden pyramidion apex (part 1)
        const float ar[2] = { 0.19f, 0.0f };
        const float ay[2] = { 0.81f, 1.00f };
        vb_add_lathe(&b, ar, ay, 2, 4, 0.0f, 0.0f, 0.0f, 1.0f);
        sVista.meshes[VISTA_MESH_PYRAMID] = finish_vista_mesh(&b);
    }

    // 6. MESH_BALLOON: Iconic Striped Mushroom Kingdom Hot-Air Balloon
    {
        b.nv = b.ni = 0;
        // Teardrop striped envelope (part 0)
        const float br[8] = { 0.16f, 0.28f, 0.56f, 0.78f, 0.84f, 0.70f, 0.42f, 0.0f };
        const float by[8] = { 0.14f, 0.26f, 0.48f, 0.74f, 0.98f, 1.22f, 1.40f, 1.48f };
        vb_add_lathe(&b, br, by, 8, 18, 0.0f, 0.0f, 0.0f, 0.0f);
        // Hanging wicker basket + thin ropes (part 1)
        vb_add_box(&b, 0.0f, -0.06f, 0.0f, 0.18f, 0.14f, 0.18f, 1.0f);
        vb_add_box(&b,  0.14f, 0.09f,  0.14f, 0.015f, 0.08f, 0.015f, 1.0f);
        vb_add_box(&b, -0.14f, 0.09f,  0.14f, 0.015f, 0.08f, 0.015f, 1.0f);
        vb_add_box(&b,  0.14f, 0.09f, -0.14f, 0.015f, 0.08f, 0.015f, 1.0f);
        vb_add_box(&b, -0.14f, 0.09f, -0.14f, 0.015f, 0.08f, 0.015f, 1.0f);
        sVista.meshes[VISTA_MESH_BALLOON] = finish_vista_mesh(&b);
    }

    // 7. MESH_AIRSHIP: Distant Mario Wooden Sky Airship with sails & glowing stern cabin
    {
        b.nv = b.ni = 0;
        // Wooden hull & raised stern deck (part 0)
        vb_add_box(&b,  0.00f, 0.18f, 0.0f, 1.15f, 0.24f, 0.44f, 0.0f);
        vb_add_box(&b, -0.78f, 0.50f, 0.0f, 0.42f, 0.24f, 0.46f, 0.0f);
        // Tapered prow & brass trim (part 2)
        vb_add_box(&b,  1.28f, 0.26f, 0.0f, 0.34f, 0.12f, 0.22f, 2.0f);
        vb_add_box(&b,  0.00f, 0.42f, 0.0f, 1.18f, 0.04f, 0.48f, 2.0f);
        // Main mast & billowing cream/striped sails (part 1)
        vb_add_box(&b,  0.16f, 0.96f, 0.0f, 0.04f, 0.62f, 0.04f, 0.0f);
        vb_add_box(&b,  0.22f, 0.98f, 0.0f, 0.05f, 0.42f, 0.72f, 1.0f);
        vb_add_box(&b,  0.72f, 0.78f, 0.0f, 0.04f, 0.28f, 0.50f, 1.0f);
        // Glowing golden stern cabin portholes (part 4)
        vb_add_box(&b, -0.78f, 0.52f,  0.47f, 0.22f, 0.09f, 0.03f, 4.0f);
        vb_add_box(&b, -0.78f, 0.52f, -0.47f, 0.22f, 0.09f, 0.03f, 4.0f);
        vb_add_box(&b, -1.21f, 0.52f,  0.00f, 0.03f, 0.10f, 0.26f, 4.0f);
        sVista.meshes[VISTA_MESH_AIRSHIP] = finish_vista_mesh(&b);
    }

#if defined(__APPLE__) || defined(__linux__)
    sVista.program = new_program(SHADER(vs_vista), SHADER(fs_vista));
#else
    if (sRenderers[renderer].type == BGFX_RENDERER_TYPE_VULKAN) {
        sVista.program = new_program(bgfx_copy(vs_vista_spv, sizeof(vs_vista_spv)),
                                     bgfx_copy(fs_vista_spv, sizeof(fs_vista_spv)));
    } else if (sRenderers[renderer].type == BGFX_RENDERER_TYPE_OPENGL) {
        sVista.program = new_program(bgfx_copy(vs_vista_glsl, sizeof(vs_vista_glsl)),
                                     bgfx_copy(fs_vista_glsl, sizeof(fs_vista_glsl)));
    } else {
        return; // DXBC requires compiling vs_vista/fs_vista on Windows
    }
#endif
    sVista.uniform = new_uniform("u_vista", 2);
    sVista.ready = true;
}

static void vista_push(struct VistaInstance *list, int *count,
                       float x, float y, float z, float sXZ, float sY, float yaw,
                       float bobAmp, float bobPhase,
                       float pr, float pg, float pb, int kind,
                       float ar, float ag, float ab, float extra) {
    if (*count >= MAX_VISTA_INSTANCES) {
        return;
    }
    list[(*count)++] = (struct VistaInstance) {
        .pos_scale = { x, y, z, sXZ },
        .shape     = { sY, yaw, bobAmp, bobPhase },
        .primary   = { pr, pg, pb, (float) kind },
        .accent    = { ar, ag, ab, extra },
    };
}

static void submit_vista_mesh(enum VistaMeshId id, const struct VistaInstance *list, int count, const float u[2][4]) {
    if (count <= 0) {
        return;
    }
    const struct VistaMesh *m = &sVista.meshes[id];
    bgfx_instance_data_buffer_t inst;
    const uint32_t room = bgfx_get_avail_instance_data_buffer((uint32_t) count, sizeof(*list));
    uint32_t n = (uint32_t) count < room ? (uint32_t) count : room;
    if (n == 0) {
        return;
    }
    bgfx_alloc_instance_data_buffer(&inst, n, sizeof(*list));
    memcpy(inst.data, list, n * sizeof(*list));
    bgfx_set_instance_data_buffer(&inst, 0, n);
    bgfx_set_vertex_buffer(0, m->vb, 0, UINT32_MAX);
    bgfx_set_index_buffer(m->ib, 0, m->num_indices);
    set_scene_uniforms();
    bgfx_set_uniform(sVista.uniform, u, 2);
    bgfx_set_state(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_CULL_CCW | BGFX_STATE_MSAA, 0);
    bgfx_submit(sView, sVista.program, 0, BGFX_DISCARD_ALL);
}

// Draws the true 3D "World Beyond" Mushroom Kingdom scenery right after the skybox,
// then clears depth so the playable level always renders cleanly in front with zero clipping!
static void draw_world_beyond(void) {
    const struct SceneEffects *scene = &gSceneEffects;
    const struct SceneDay *day = &scene->day;
    if (!sVista.ready || !scene->valid || scene->underwater || scene->vista_biome <= 0) {
        return;
    }
    // Respect Classic 1996 mode (F2): only render the 3D World Beyond when Enhanced scenery/haze is active
    if (!configTrees && !configHaze && !configClouds) {
        return;
    }

    const int biome = scene->vista_biome;
    const float t = scene->particles.time;
    const float night = day->active ? day->night : 0.0f;
    const float storm = configClouds ? scene->clouds : 0.0f;
    const float warm = day->active ? day->own_haze * (1.0f - night) : 0.0f;

    // Match the active sky horizon / haze and sun/sunset tint
    float u[2][4] = { { 0 } };
    for (int i = 0; i < 3; i++) {
        float h = day->active ? day->horizon[i] : scene->haze_color[i];
        u[0][i] = h + (scene->haze_color[i] * 0.85f - h) * storm * 0.7f;
    }
    u[0][3] = night;
    u[1][0] = 1.00f;
    u[1][1] = 0.96f - 0.30f * warm - 0.16f * night;
    u[1][2] = 0.88f - 0.52f * warm + 0.12f * night;
    u[1][3] = storm;

    struct VistaInstance hills[64], houses[32], towers[24], islands[24], pyramids[24], balloons[12], ships[4];
    int nHills = 0, nHouses = 0, nTowers = 0, nIslands = 0, nPyramids = 0, nBalloons = 0, nShips = 0;

    if (biome == 1 || biome == 2) {
        // === BIOME 1 (PEACH'S CASTLE GROUNDS) & BIOME 2 (BOB, THI, JRB, TTM): MUSHROOM KINGDOM ===
        // Far ring of towering rounded Super Mario hills & snow-dusted Mushroom Kingdom peaks
        const int farCount = 18;
        for (int k = 0; k < farCount; k++) {
            float a = (float) k * (6.2831853f / (float) farCount) + 0.18f * sinf((float) k * 2.3f);
            float dist = 25000.0f + 4200.0f * sinf((float) k * 1.9f);
            float sXZ = 6200.0f + 2200.0f * (0.5f + 0.5f * cosf((float) k * 2.7f));
            float sY  = (biome == 1 ? 6800.0f : 6200.0f) + 2900.0f * (0.5f + 0.5f * sinf((float) k * 3.1f + 0.8f));
            float baseY = biome == 1 ? -900.0f : -1600.0f;
            float snowCap = (sY > 7900.0f) ? 1.0f : 0.0f;
            float greenShift = 0.5f + 0.5f * sinf((float) k * 1.7f);
            vista_push(hills, &nHills, cosf(a) * dist, baseY, sinf(a) * dist, sXZ, sY, a, 0.0f, 0.0f,
                       0.24f + 0.10f * greenShift, 0.58f + 0.10f * greenShift, 0.24f + 0.06f * greenShift, 0,
                       0.44f, 0.38f, 0.28f, snowCap);
        }
        // Closer ring of lush emerald rounded Mario hills framing the castle valley
        const int nearCount = 14;
        for (int k = 0; k < nearCount; k++) {
            float a = (float) k * (6.2831853f / (float) nearCount) + 0.22f;
            float dist = 15800.0f + 2400.0f * cosf((float) k * 2.1f);
            float sXZ = 4400.0f + 1300.0f * (0.5f + 0.5f * sinf((float) k * 1.7f));
            float sY  = (biome == 1 ? 3900.0f : 3400.0f) + 1400.0f * (0.5f + 0.5f * cosf((float) k * 2.9f));
            float baseY = biome == 1 ? -700.0f : -1400.0f;
            vista_push(hills, &nHills, cosf(a) * dist, baseY, sinf(a) * dist, sXZ, sY, a + 0.6f, 0.0f, 0.0f,
                       0.22f, 0.66f, 0.20f, 0, 0.42f, 0.34f, 0.22f, 0.0f);
        }

        // Toad Town Mushroom Houses perched visibly on the scenic hills around the kingdom!
        static const float toadCols[3][3] = {
            { 0.94f, 0.18f, 0.16f }, // Classic Red Toad House
            { 0.18f, 0.52f, 0.96f }, // Blue Toad House
            { 0.98f, 0.78f, 0.14f }, // Yellow Toad House
        };
        const int numHouses = biome == 1 ? 11 : 6;
        for (int k = 0; k < numHouses; k++) {
            // Cluster Toad Town across the scenic east, west, and south hills (and behind the castle flanks)
            float a = (biome == 1) ? (-2.65f + (float) k * 0.54f) : ((float) k * 1.05f + 0.35f);
            float dist = 13600.0f + 2600.0f * (k % 3);
            float hy = (biome == 1 ? 2650.0f : 2100.0f) + 520.0f * sinf((float) k * 2.1f);
            float sc = 860.0f + 200.0f * (k % 3);
            const float *tc = toadCols[k % 3];
            vista_push(houses, &nHouses, cosf(a) * dist, hy, sinf(a) * dist, sc, sc, a + 3.14159f, 0.0f, 0.0f,
                       tc[0], tc[1], tc[2], 1, 1.0f, 1.0f, 1.0f, 0.0f);
        }

        // Distant Mushroom Kingdom Watchtowers on hill crests
        const int numTowers = biome == 1 ? 6 : 5;
        for (int k = 0; k < numTowers; k++) {
            float a = (float) k * (6.2831853f / (float) numTowers) + 0.52f;
            float dist = 18200.0f + 3400.0f * (k & 1);
            float ty = (biome == 1 ? 3400.0f : 2800.0f) + 750.0f * (k % 2);
            float sc = 960.0f + 240.0f * (k % 2);
            bool redRoof = (k % 2 == 0);
            vista_push(towers, &nTowers, cosf(a) * dist, ty, sinf(a) * dist, sc, sc * 1.25f, a, 0.0f, 0.0f,
                       redRoof ? 0.86f : 0.22f, redRoof ? 0.24f : 0.48f, redRoof ? 0.20f : 0.90f, 2,
                       1.00f, 0.84f, 0.26f, 0.0f);
        }

        // Floating Sky Islands with stylized trees & shimmering waterfalls in the sky!
        const int numIslands = biome == 1 ? 5 : 7;
        for (int k = 0; k < numIslands; k++) {
            float a = (float) k * (6.2831853f / (float) numIslands) + 0.42f;
            float dist = 15400.0f + 4600.0f * (k % 3);
            float iy = 4800.0f + 1500.0f * (k % 3);
            float sc = 1550.0f + 480.0f * (k % 2);
            vista_push(islands, &nIslands, cosf(a) * dist, iy, sinf(a) * dist, sc, sc * 0.92f, a + 2.4f,
                       115.0f, (float) k * 1.7f,
                       0.24f, 0.72f, 0.22f, 3, 0.56f, 0.42f, 0.30f, 0.0f);
        }

        // Slowly drifting striped Mushroom Kingdom Hot-Air Balloons!
        static const float balP[3][3] = { { 0.95f, 0.20f, 0.20f }, { 0.18f, 0.58f, 0.96f }, { 0.98f, 0.74f, 0.12f } };
        static const float balA[3][3] = { { 0.98f, 0.88f, 0.22f }, { 0.98f, 0.96f, 0.92f }, { 0.92f, 0.22f, 0.54f } };
        for (int k = 0; k < 3; k++) {
            float a = t * (0.011f + 0.003f * k) * ((k & 1) ? -1.0f : 1.0f) + (float) k * 2.15f + 0.5f;
            float dist = 14800.0f + 2900.0f * k;
            float by = 5200.0f + 1150.0f * k;
            float sc = 760.0f + 140.0f * k;
            vista_push(balloons, &nBalloons, cosf(a) * dist, by, sinf(a) * dist, sc, sc, a,
                       140.0f, (float) k * 2.3f,
                       balP[k][0], balP[k][1], balP[k][2], 5, balA[k][0], balA[k][1], balA[k][2], 0.0f);
        }

        // One iconic wooden Mario Sky Airship sailing gracefully far across the horizon!
        {
            float a = t * 0.014f + 1.15f;
            float dist = 19800.0f;
            vista_push(ships, &nShips, cosf(a) * dist, 6400.0f, sinf(a) * dist, 1550.0f, 1550.0f, -a,
                       130.0f, 0.7f, 0.46f, 0.28f, 0.15f, 6, 0.90f, 0.20f, 0.18f, 0.0f);
        }
    } else if (biome == 3) {
        // === BIOME 3 (WF, RR, TOTWC, WMOTR): FLOATING SKY KINGDOM ABOVE THE CLOUDS ===
        for (int k = 0; k < 14; k++) {
            float a = (float) k * (6.2831853f / 14.0f) + 0.15f * sinf((float) k * 3.0f);
            float dist = 13200.0f + 5400.0f * (k % 3);
            float iy = 900.0f + 2100.0f * (k % 4) - 600.0f;
            float sc = 1650.0f + 650.0f * (k % 3);
            vista_push(islands, &nIslands, cosf(a) * dist, iy, sinf(a) * dist, sc, sc * 0.95f, a + 2.0f,
                       125.0f, (float) k * 1.4f,
                       0.25f, 0.72f, 0.24f, 3, 0.54f, 0.44f, 0.36f, 0.0f);
            if (k % 3 == 0) {
                // Castle watchtower perched on top of every 3rd sky island!
                vista_push(towers, &nTowers, cosf(a) * dist, iy + sc * 0.22f, sinf(a) * dist,
                           sc * 0.42f, sc * 0.56f, a, 125.0f, (float) k * 1.4f,
                           0.88f, 0.24f, 0.22f, 2, 1.0f, 0.85f, 0.26f, 0.0f);
            } else if (k % 3 == 1) {
                // Cozy Toad cottage perched on sky island!
                vista_push(houses, &nHouses, cosf(a) * dist, iy + sc * 0.22f, sinf(a) * dist,
                           sc * 0.40f, sc * 0.40f, a + 3.14f, 125.0f, (float) k * 1.4f,
                           (k & 1) ? 0.94f : 0.18f, (k & 1) ? 0.18f : 0.56f, (k & 1) ? 0.16f : 0.96f, 1,
                           1.0f, 1.0f, 1.0f, 0.0f);
            }
        }
        // Two wooden Sky Airships cruising between the floating islands
        for (int k = 0; k < 2; k++) {
            float a = t * (0.016f + 0.004f * k) * (k == 0 ? 1.0f : -1.0f) + (float) k * 3.14f + 0.8f;
            float dist = 14500.0f + 4200.0f * k;
            vista_push(ships, &nShips, cosf(a) * dist, 2800.0f + 1600.0f * k, sinf(a) * dist,
                       1500.0f, 1500.0f, k == 0 ? -a : -a + 3.14159f, 130.0f, (float) k * 2.0f,
                       0.48f, 0.28f, 0.16f, 6, 0.92f, 0.20f, 0.18f, 0.0f);
        }
        // 4 Colorful Mario Hot-Air Balloons
        static const float bp[4][3] = { { 0.95f, 0.22f, 0.20f }, { 0.20f, 0.62f, 0.98f }, { 0.98f, 0.78f, 0.12f }, { 0.30f, 0.82f, 0.36f } };
        for (int k = 0; k < 4; k++) {
            float a = t * 0.012f * ((k & 1) ? 1.0f : -1.0f) + (float) k * 1.57f;
            float dist = 12600.0f + 2600.0f * (k % 2);
            vista_push(balloons, &nBalloons, cosf(a) * dist, 3200.0f + 900.0f * k, sinf(a) * dist,
                       780.0f, 780.0f, a, 150.0f, (float) k * 1.8f,
                       bp[k][0], bp[k][1], bp[k][2], 5, 0.98f, 0.96f, 0.90f, 0.0f);
        }
    } else if (biome == 4) {
        // === BIOME 4 (CCM, SL): SNOWY MARIO ALPINE PEAKS, ICE TOWERS & COZY SNOW COTTAGES ===
        for (int k = 0; k < 18; k++) {
            float a = (float) k * (6.2831853f / 18.0f) + 0.14f * sinf((float) k * 2.5f);
            float dist = 19000.0f + 5600.0f * (k % 3);
            float sXZ = 5400.0f + 1900.0f * (k % 2);
            float sY  = 6400.0f + 3400.0f * (0.5f + 0.5f * sinf((float) k * 2.9f));
            vista_push(hills, &nHills, cosf(a) * dist, -2600.0f, sinf(a) * dist, sXZ, sY, a, 0.0f, 0.0f,
                       0.38f, 0.52f, 0.72f, 0, 0.30f, 0.40f, 0.56f, 2.0f); // extra=2.0 -> deep snow coverage
        }
        // Cozy snowy Mushroom Cottages with warm golden glowing windows on the snow hills
        for (int k = 0; k < 6; k++) {
            float a = (float) k * (6.2831853f / 6.0f) + 0.4f;
            float dist = 14800.0f + 2400.0f * (k & 1);
            vista_push(houses, &nHouses, cosf(a) * dist, 1900.0f + 650.0f * (k % 2), sinf(a) * dist,
                       920.0f, 920.0f, a + 3.14f, 0.0f, 0.0f,
                       0.22f, 0.54f, 0.92f, 1, 1.0f, 1.0f, 1.0f, 0.0f);
        }
        // Floating snowy sky islets
        for (int k = 0; k < 5; k++) {
            float a = (float) k * (6.2831853f / 5.0f) + 0.85f;
            float dist = 16000.0f + 3500.0f * (k & 1);
            vista_push(islands, &nIslands, cosf(a) * dist, 4200.0f + 1100.0f * (k % 2), sinf(a) * dist,
                       1500.0f, 1400.0f, a, 100.0f, (float) k * 1.9f,
                       0.88f, 0.95f, 1.00f, 3, 0.40f, 0.52f, 0.68f, 1.0f);
        }
    } else if (biome == 5) {
        // === BIOME 5 (SSL): MONUMENTAL 3D DESERT PYRAMIDS, OBELISKS & SANDSTONE MESAS ===
        for (int k = 0; k < 10; k++) {
            float a = (float) k * (6.2831853f / 10.0f) + 0.25f;
            float dist = 15200.0f + 5200.0f * (k % 3);
            float sXZ = 3600.0f + 2100.0f * (k % 2);
            float sY  = 3400.0f + 2400.0f * (0.5f + 0.5f * cosf((float) k * 2.1f));
            vista_push(pyramids, &nPyramids, cosf(a) * dist, -600.0f, sinf(a) * dist, sXZ, sY, a + 0.785f, 0.0f, 0.0f,
                       0.86f, 0.66f, 0.36f, 4, 1.00f, 0.84f, 0.28f, 0.0f);
        }
        // Soft sunlit desert dunes & mesas behind the pyramids
        for (int k = 0; k < 14; k++) {
            float a = (float) k * (6.2831853f / 14.0f) + 0.1f;
            float dist = 24000.0f + 3500.0f * (k & 1);
            vista_push(hills, &nHills, cosf(a) * dist, -900.0f, sinf(a) * dist,
                       6400.0f, 3200.0f + 1600.0f * (k % 2), a, 0.0f, 0.0f,
                       0.88f, 0.68f, 0.38f, 0, 0.74f, 0.48f, 0.24f, 0.0f);
        }
        // Tall golden desert obelisks
        for (int k = 0; k < 6; k++) {
            float a = (float) k * (6.2831853f / 6.0f) + 0.65f;
            float dist = 14200.0f + 2000.0f * (k & 1);
            vista_push(pyramids, &nPyramids, cosf(a) * dist, -400.0f, sinf(a) * dist,
                       780.0f, 4400.0f + 900.0f * (k % 2), a, 0.0f, 0.0f,
                       0.82f, 0.60f, 0.34f, 4, 1.00f, 0.86f, 0.32f, 0.0f);
        }
    }

    submit_vista_mesh(VISTA_MESH_HILL,       hills,    nHills,    u);
    submit_vista_mesh(VISTA_MESH_TOAD_HOUSE, houses,   nHouses,   u);
    submit_vista_mesh(VISTA_MESH_TOWER,      towers,   nTowers,   u);
    submit_vista_mesh(VISTA_MESH_ISLAND,     islands,  nIslands,  u);
    submit_vista_mesh(VISTA_MESH_PYRAMID,    pyramids, nPyramids, u);
    submit_vista_mesh(VISTA_MESH_BALLOON,    balloons, nBalloons, u);
    submit_vista_mesh(VISTA_MESH_AIRSHIP,    ships,    nShips,    u);

    // Clear ONLY depth so the playable SM64 level renders cleanly in front of the 3D World Beyond!
    next_view(sScene.scene.buffer, 0, 0, sSceneWidth, sSceneHeight, BGFX_CLEAR_DEPTH, 0);
    bgfx_touch(sView);
    sViewportChanged = true;
}
