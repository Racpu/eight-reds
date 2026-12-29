// Part of gfx_bgfx.c: True 3D "World Beyond" distant scenery.
// Multi-tier sculpted alpine mountain ranges, rolling green foothills, grounded village cottages
// with chimney smoke, castle watchtowers, calm-day hot-air balloons, organic floating cliff
// islands with true alpha-blended parabolic waterfalls & mist plumes, and faithful distant 3D
// landmarks connecting neighboring worlds across the horizon.

#define MAX_VISTA_INSTANCES 160

enum VistaMeshId {
    VISTA_MESH_FOOTHILL = 0,
    VISTA_MESH_MOUNTAIN,
    VISTA_MESH_TOAD_HOUSE,
    VISTA_MESH_TOWER,
    VISTA_MESH_ISLAND,
    VISTA_MESH_PYRAMID,
    VISTA_MESH_BALLOON,
    VISTA_MESH_AIRSHIP,
    VISTA_MESH_WATERFALL,     // Pass 2: true alpha-blended parabolic waterfall + spray mist plume
    VISTA_MESH_FORTRESS,      // Distant Level 2 sky fortress landmark (visible high above Level 1)
    VISTA_MESH_CASTLE,        // Distant Peach's Castle landmark (visible across the valley from Level 1)
    VISTA_MESH_SPIRAL_PEAK,   // Distant Level 1 terraced spiral mountain (visible from Level 2)
    VISTA_MESH_SEA,           // True 3D distant ocean plane (100% pitch-locked to mountains & islands!)
    VISTA_MESH_BIRD,          // Living 3D animated bird (doves, seagulls, songbirds, hawks)
    VISTA_MESH_BAT,           // Living 3D animated nocturnal bat (night skies, BBH, Courtyard)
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

// Recomputes area-weighted smooth vertex normals over [v0..b->nv) using triangles [i0..b->ni)
static void vb_recompute_normals(struct VistaBuilder *b, int v0, int i0) {
    for (int k = v0; k < b->nv; k++) {
        b->v[k].norm[0] = 0.0f;
        b->v[k].norm[1] = 0.0f;
        b->v[k].norm[2] = 0.0f;
    }
    for (int k = i0; k + 2 < b->ni; k += 3) {
        uint16_t ia = b->i[k], ib = b->i[k + 1], ic = b->i[k + 2];
        const float *pa = b->v[ia].pos;
        const float *pb = b->v[ib].pos;
        const float *pc = b->v[ic].pos;
        float e1x = pb[0] - pa[0], e1y = pb[1] - pa[1], e1z = pb[2] - pa[2];
        float e2x = pc[0] - pa[0], e2y = pc[1] - pa[1], e2z = pc[2] - pa[2];
        float nx = e1y * e2z - e1z * e2y;
        float ny = e1z * e2x - e1x * e2z;
        float nz = e1x * e2y - e1y * e2x;
        uint16_t tri[3] = { ia, ib, ic };
        for (int t = 0; t < 3; t++) {
            if (tri[t] >= v0) {
                b->v[tri[t]].norm[0] += nx;
                b->v[tri[t]].norm[1] += ny;
                b->v[tri[t]].norm[2] += nz;
            }
        }
    }
    for (int k = v0; k < b->nv; k++) {
        float nx = b->v[k].norm[0], ny = b->v[k].norm[1], nz = b->v[k].norm[2];
        float len = sqrtf(nx * nx + ny * ny + nz * nz);
        if (len > 1e-6f) {
            b->v[k].norm[0] = nx / len;
            b->v[k].norm[1] = ny / len;
            b->v[k].norm[2] = nz / len;
        } else {
            b->v[k].norm[0] = 0.0f;
            b->v[k].norm[1] = 1.0f;
            b->v[k].norm[2] = 0.0f;
        }
    }
}

// Smooth surface of revolution around Y (profile points (r[k], y[k]) from bottom to top)
static void vb_add_lathe(struct VistaBuilder *b, const float *r, const float *y, int rings, int segs,
                         float ox, float oy, float oz, float part) {
    const uint16_t base = (uint16_t) b->nv;
    for (int k = 0; k < rings; k++) {
        float dr = (k + 1 < rings ? r[k + 1] : r[k]) - (k > 0 ? r[k - 1] : r[k]);
        float dy = (k + 1 < rings ? y[k + 1] : y[k]) - (k > 0 ? y[k - 1] : y[k]);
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

// Axis-aligned 3D box (optionally rotated around Y by yaw)
static void vb_add_box_rot(struct VistaBuilder *b, float cx, float cy, float cz,
                           float hx, float hy, float hz, float yaw, float part) {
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
    float cyw = cosf(yaw), syw = sinf(yaw);
    for (int f = 0; f < 6; f++) {
        uint16_t base = (uint16_t) b->nv;
        float nx = norms[f][0] * cyw + norms[f][2] * syw;
        float ny = norms[f][1];
        float nz = -norms[f][0] * syw + norms[f][2] * cyw;
        for (int k = 0; k < 4; k++) {
            float lx = faces[f][k][0] * hx;
            float ly = faces[f][k][1] * hy;
            float lz = faces[f][k][2] * hz;
            float rx = lx * cyw + lz * syw;
            float rz = -lx * syw + lz * cyw;
            vb_push_v(b, cx + rx, cy + ly, cz + rz, nx, ny, nz, part);
        }
        vb_tri(b, base, base + 1, base + 2);
        vb_tri(b, base, base + 2, base + 3);
    }
}

static void vb_add_box(struct VistaBuilder *b, float cx, float cy, float cz, float hx, float hy, float hz, float part) {
    vb_add_box_rot(b, cx, cy, cz, hx, hy, hz, 0.0f, part);
}

// Smooth ellipsoid/sphere puff (for stylized organic tree crowns & chimney smoke)
static void vb_add_puff(struct VistaBuilder *b, float cx, float cy, float cz,
                        float rx, float ry, float rz, int segs, int rings, float part) {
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

// Sculpted irregular floating rock cliff chunk (asymmetric overhangs, terraces & craggy keel)
static void vb_add_crag_island(struct VistaBuilder *b, float ox, float oy, float oz,
                               float sx, float sy, float sz, float seed, int segs, float rockPart, float turfPart) {
    const int v0 = b->nv;
    const int i0 = b->ni;
    const int rings = 10;
    const float baseR[10] = { 0.0f, 0.14f, 0.30f, 0.46f, 0.64f, 0.78f, 0.90f, 1.00f, 1.02f, 0.96f };
    const float baseY[10] = { -1.35f, -1.12f, -0.84f, -0.58f, -0.38f, -0.22f, -0.10f, -0.02f, 0.03f, 0.06f };
    for (int k = 0; k < rings; k++) {
        float t = (float) k / (float) (rings - 1);
        // Slightly off-center keel so the floating rock feels organically fractured, never a spun cone!
        float keelShiftX = (1.0f - t) * (1.0f - t) * 0.22f * cosf(seed * 2.1f);
        float keelShiftZ = (1.0f - t) * (1.0f - t) * 0.20f * sinf(seed * 1.7f);
        for (int s = 0; s < segs; s++) {
            float a = (float) s * (6.2831853f / (float) segs);
            float jag = 1.0f
                + 0.20f * sinf(a * 2.0f + seed + k * 0.35f)
                + 0.14f * cosf(a * 3.0f - seed * 1.3f + k * 0.65f)
                + 0.09f * sinf(a * 5.0f + k * 1.15f);
            // Stepped horizontal cliff shelves
            float shelf = (k == 4 || k == 6) ? 1.07f : 1.0f;
            if (k == 0 || k >= rings - 2) {
                jag = 1.0f + (jag - 1.0f) * 0.48f;
            }
            float r = baseR[k] * jag * shelf;
            float yOff = (k > 0 && k < rings - 2) ? (0.07f * sinf(a * 4.0f + seed + k * 1.4f)) : 0.0f;
            vb_push_v(b, ox + (keelShiftX + r * cosf(a)) * sx, oy + (baseY[k] + yOff) * sy,
                      oz + (keelShiftZ + r * sinf(a)) * sz, cosf(a), -0.3f, sinf(a), rockPart);
        }
    }
    for (int k = 0; k < rings - 1; k++) {
        for (int s = 0; s < segs; s++) {
            int s2 = (s + 1) % segs;
            uint16_t v00 = (uint16_t) (v0 + k * segs + s);
            uint16_t v01 = (uint16_t) (v0 + k * segs + s2);
            uint16_t v10 = (uint16_t) (v0 + (k + 1) * segs + s);
            uint16_t v11 = (uint16_t) (v0 + (k + 1) * segs + s2);
            vb_tri(b, v00, v10, v11);
            vb_tri(b, v00, v11, v01);
        }
    }
    vb_recompute_normals(b, v0, i0);

    // Organic overhanging grassy plateau turf cap
    const int tv0 = b->nv, ti0 = b->ni;
    const int tRings = 6;
    const float gr[6] = { 0.94f, 1.05f, 1.01f, 0.78f, 0.42f, 0.0f };
    const float gy[6] = { 0.01f, 0.06f, 0.14f, 0.22f, 0.26f, 0.28f };
    for (int k = 0; k < tRings; k++) {
        for (int s = 0; s < segs; s++) {
            float a = (float) s * (6.2831853f / (float) segs);
            float jag = 1.0f + 0.10f * sinf(a * 2.0f + seed) + 0.07f * cosf(a * 3.0f - seed * 1.3f);
            float r = gr[k] * jag;
            float hill = (k >= 2) ? (0.04f * sinf(a * 2.0f + seed * 0.7f)) : 0.0f;
            vb_push_v(b, ox + r * cosf(a) * sx, oy + (gy[k] + hill) * sy, oz + r * sinf(a) * sz, 0.0f, 1.0f, 0.0f, turfPart);
        }
    }
    for (int k = 0; k < tRings - 1; k++) {
        for (int s = 0; s < segs; s++) {
            int s2 = (s + 1) % segs;
            uint16_t v00 = (uint16_t) (tv0 + k * segs + s);
            uint16_t v01 = (uint16_t) (tv0 + k * segs + s2);
            uint16_t v10 = (uint16_t) (tv0 + (k + 1) * segs + s);
            uint16_t v11 = (uint16_t) (tv0 + (k + 1) * segs + s2);
            vb_tri(b, v00, v10, v11);
            vb_tri(b, v00, v11, v01);
        }
    }
    vb_recompute_normals(b, tv0, ti0);
}

// Analytic height of VISTA_MESH_FOOTHILL in local unit space (r in [0..1])
// Used identically by mesh builder AND village/tower grounding so NOTHING ever floats!
static float foothill_local_y(float lx, float lz) {
    float r = sqrtf(lx * lx + lz * lz);
    if (r >= 1.0f) {
        return -0.10f;
    }
    float a = atan2f(lz, lx);
    float core = 1.0f - r * r;
    float base = core * sqrtf(fmaxf(core, 0.0f));
    float lobe1 = 0.34f * expf(-((lx - 0.42f) * (lx - 0.42f) + (lz - 0.16f) * (lz - 0.16f)) / 0.18f);
    float lobe2 = 0.24f * expf(-((lx + 0.46f) * (lx + 0.46f) + (lz + 0.24f) * (lz + 0.24f)) / 0.20f);
    float edgeFade = fminf(fmaxf((1.0f - r) / 0.28f, 0.0f), 1.0f);
    float undul = (0.045f * sinf(a * 2.0f + 0.5f) + 0.025f * cosf(a * 3.0f - 0.9f)) * r * edgeFade;
    float h = (base * 0.88f + (lobe1 + lobe2) * edgeFade + undul) / 0.98f;
    return h - 0.10f * (1.0f - edgeFade);
}

// Evaluates exact world position on a placed foothill at local offset (lx, lz)
static void foothill_point_world(const struct VistaInstance *hill, float lx, float lz, float *wx, float *wy, float *wz) {
    float sXZ = hill->pos_scale[3];
    float sY  = hill->shape[0];
    float yaw = hill->shape[1];
    float cy = cosf(yaw), sy = sinf(yaw);
    float sx = lx * sXZ, sz = lz * sXZ;
    *wx = hill->pos_scale[0] + (sx * cy + sz * sy);
    *wz = hill->pos_scale[2] + (-sx * sy + sz * cy);
    *wy = hill->pos_scale[1] + foothill_local_y(lx, lz) * sY;
}

// Sweeping multi-peak craggy alpine mountain massif (broad connected ridges & natural saddles)
static float mountain_local_y(float lx, float lz) {
    float r = sqrtf(lx * lx + lz * lz);
    if (r >= 1.0f) {
        return -0.14f;
    }
    float a = atan2f(lz, lx);
    // Broad sweeping alpine massif with 4 asymmetric interlocking peaks & connecting ridge saddles
    float d1 = sqrtf((lx + 0.06f) * (lx + 0.06f) + (lz - 0.04f) * (lz - 0.04f));
    float p1 = powf(fmaxf(0.0f, 1.0f - d1 * 1.06f), 1.46f);
    float d2 = sqrtf((lx - 0.42f) * (lx - 0.42f) + (lz + 0.12f) * (lz + 0.12f));
    float p2 = 0.72f * powf(fmaxf(0.0f, 1.0f - d2 * 1.45f), 1.38f);
    float d3 = sqrtf((lx + 0.46f) * (lx + 0.46f) + (lz + 0.20f) * (lz + 0.20f));
    float p3 = 0.56f * powf(fmaxf(0.0f, 1.0f - d3 * 1.52f), 1.44f);
    float d4 = sqrtf((lx - 0.16f) * (lx - 0.16f) + (lz - 0.42f) * (lz - 0.42f));
    float p4 = 0.46f * powf(fmaxf(0.0f, 1.0f - d4 * 1.58f), 1.36f);

    float h = fmaxf(fmaxf(p1, p2), fmaxf(p3, p4));
    h += 0.15f * (p1 * p2 + p1 * p3 + p1 * p4);

    // Sharp alpine arêtes, eroded gullies & natural rock ribs
    float ridge1 = 1.0f - fabsf(sinf(a * 3.0f + r * 3.1f + 0.4f));
    float ridge2 = 1.0f - fabsf(sinf(a * 5.0f - r * 4.5f + 1.7f));
    float ridge3 = 1.0f - fabsf(sinf(lx * 7.8f - lz * 6.4f + 0.9f));
    float crag   = sinf(lx * 10.5f + lz * 6.8f) * cosf(lz * 9.2f - lx * 5.6f);
    float env = fminf(fmaxf((1.0f - r) / 0.22f, 0.0f), 1.0f) * fminf(r * 3.2f, 1.0f);
    h += (0.095f * ridge1 * ridge1 + 0.048f * ridge2 + 0.036f * ridge3 + 0.028f * crag) * env * (0.35f + 0.65f * h);

    float edgeFade = fminf(fmaxf((1.0f - r) / 0.20f, 0.0f), 1.0f);
    return h * edgeFade - 0.14f * (1.0f - edgeFade);
}

// Terraced spiral mountain silhouette for Level 1 (Bob-omb Battlefield) seen from Level 2
static float spiral_peak_local_y(float lx, float lz) {
    float r = sqrtf(lx * lx + lz * lz);
    if (r >= 1.0f) {
        return -0.14f;
    }
    float a = atan2f(lz, lx);
    // Iconic stepped spiral path climbing up to a flat summit fortress pad!
    float base = powf(fmaxf(0.0f, 1.0f - r * 1.02f), 1.15f);
    // Flatten the very top into King Bob-omb's circular summit arena
    if (r < 0.20f) {
        base = 0.88f + 0.04f * (1.0f - r / 0.20f);
    }
    // Gentle spiral terrace shelf carving around the cone
    float spiral = sinf(r * 14.0f + a * 1.0f);
    float step = 0.045f * spiral * fminf(r * 4.0f, 1.0f) * fminf(fmaxf((1.0f - r) * 3.0f, 0.0f), 1.0f);
    float edgeFade = fminf(fmaxf((1.0f - r) / 0.18f, 0.0f), 1.0f);
    return (base + step) * edgeFade - 0.14f * (1.0f - edgeFade);
}

// Flat unit disk at y=0 for VISTA_MESH_SEA (true 3D distant ocean plane)
static float sea_flat_y(float lx, float lz) {
    (void) lx;
    (void) lz;
    return 0.0f;
}

static struct VistaMesh finish_vista_mesh(struct VistaBuilder *b) {
    return (struct VistaMesh) {
        .vb = bgfx_create_vertex_buffer(bgfx_copy(b->v, b->nv * sizeof(*b->v)), &sVista.layout, BGFX_BUFFER_NONE),
        .ib = bgfx_create_index_buffer(bgfx_copy(b->i, b->ni * sizeof(*b->i)), BGFX_BUFFER_NONE),
        .num_indices = (uint32_t) b->ni,
    };
}

// Helper: builds a sculpted polar heightfield mesh with seamless recomputed normals
static void vb_add_terrain_grid(struct VistaBuilder *b, int rings, int segs,
                                float (*eval_y)(float, float), float part) {
    const int v0 = b->nv;
    const int i0 = b->ni;
    vb_push_v(b, 0.0f, eval_y(0.0f, 0.0f), 0.0f, 0.0f, 1.0f, 0.0f, part);
    for (int k = 1; k <= rings; k++) {
        float t = (float) k / (float) rings;
        float r = powf(t, 1.15f);
        for (int s = 0; s < segs; s++) {
            float a = (float) s * (6.2831853f / (float) segs);
            float lx = r * cosf(a);
            float lz = r * sinf(a);
            vb_push_v(b, lx, eval_y(lx, lz), lz, 0.0f, 1.0f, 0.0f, part);
        }
    }
    for (int s = 0; s < segs; s++) {
        int s2 = (s + 1) % segs;
        uint16_t vc = (uint16_t) v0;
        uint16_t v1 = (uint16_t) (v0 + 1 + s);
        uint16_t v2 = (uint16_t) (v0 + 1 + s2);
        vb_tri(b, vc, v2, v1);
    }
    for (int k = 1; k < rings; k++) {
        for (int s = 0; s < segs; s++) {
            int s2 = (s + 1) % segs;
            uint16_t inner0 = (uint16_t) (v0 + 1 + (k - 1) * segs + s);
            uint16_t inner1 = (uint16_t) (v0 + 1 + (k - 1) * segs + s2);
            uint16_t outer0 = (uint16_t) (v0 + 1 + k * segs + s);
            uint16_t outer1 = (uint16_t) (v0 + 1 + k * segs + s2);
            vb_tri(b, inner0, inner1, outer1);
            vb_tri(b, inner0, outer1, outer0);
        }
    }
    vb_recompute_normals(b, v0, i0);
}

// Helper: adds a small stylized organic tree (deeply grounded tapered trunk + 2-3 layered foliage puffs)
static void vb_add_mini_tree(struct VistaBuilder *b, float x, float y, float z, float s, float trunkPart, float crownPart) {
    vb_add_box(b, x, y + 0.02f * s, z, 0.036f * s, 0.30f * s, 0.036f * s, trunkPart);
    vb_add_puff(b, x, y + 0.34f * s, z, 0.16f * s, 0.15f * s, 0.16f * s, 8, 5, crownPart);
    vb_add_puff(b, x + 0.06f * s, y + 0.43f * s, z - 0.04f * s, 0.11f * s, 0.11f * s, 0.11f * s, 7, 4, crownPart);
}

// Helper: adds a curved parabolic translucent waterfall sheet (used by VISTA_MESH_WATERFALL)
static void vb_add_waterfall_curtain(struct VistaBuilder *b, float ox, float oy, float oz,
                                     float topW, float botW, float height, float arcOut,
                                     float zCurve, float part) {
    const int rows = 14;
    const int cols = 6;
    const uint16_t base = (uint16_t) b->nv;
    for (int r = 0; r <= rows; r++) {
        float f = (float) r / (float) rows; // 0 = top lip, 1 = mist tail
        // True gravity-parabola lip curving smoothly from horizontal pour into vertical cascade
        float y = oy - height * (f * f * 0.38f + f * 0.62f);
        float zArc = oz + arcOut * sqrtf(f + 0.02f);
        float hw = topW + (botW - topW) * powf(f, 0.85f);
        for (int c = 0; c <= cols; c++) {
            float u = ((float) c / (float) cols) * 2.0f - 1.0f; // -1..+1
            float x = ox + u * hw;
            float z = zArc + zCurve * (1.0f - u * u);
            float nx = u * 0.45f;
            float ny = 0.25f * (1.0f - f);
            float nz = 1.0f;
            vb_push_v(b, x, y, z, nx, ny, nz, part);
        }
    }
    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < cols; c++) {
            uint16_t a0 = base + (uint16_t) (r * (cols + 1) + c);
            uint16_t a1 = a0 + 1;
            uint16_t b0 = a0 + (uint16_t) (cols + 1);
            uint16_t b1 = b0 + 1;
            vb_tri(b, a0, b0, b1);
            vb_tri(b, a0, b1, a1);
        }
    }
}

// Smooth elliptical 3D loft along +Z (used for sleek bird/bat bodies, beaks & fan tails)
static void vb_add_z_loft(struct VistaBuilder *b, const float *z, const float *rx, const float *ry,
                          const float *yc, int rings, int segs, float part) {
    const int v0 = b->nv;
    const int i0 = b->ni;
    for (int k = 0; k < rings; k++) {
        for (int s = 0; s < segs; s++) {
            float a = (float) s * (6.2831853f / (float) segs);
            float ca = cosf(a), sa = sinf(a);
            vb_push_v(b, rx[k] * ca, yc[k] + ry[k] * sa, z[k], ca, sa, 0.0f, part);
        }
    }
    for (int k = 0; k < rings - 1; k++) {
        for (int s = 0; s < segs; s++) {
            int s2 = (s + 1) % segs;
            uint16_t a0 = (uint16_t) (v0 + k * segs + s);
            uint16_t a1 = (uint16_t) (v0 + k * segs + s2);
            uint16_t b0 = (uint16_t) (v0 + (k + 1) * segs + s);
            uint16_t b1 = (uint16_t) (v0 + (k + 1) * segs + s2);
            vb_tri(b, a0, a1, b1);
            vb_tri(b, a0, b1, b0);
        }
    }
    vb_recompute_normals(b, v0, i0);
}

struct WingStation {
    float x, zLead, zTrail, yOff, thick;
};

// Closed solid 3D airfoil/membrane wing pair (+X and -X) with smooth outward normals
static void vb_add_wing_pair(struct VistaBuilder *b, const struct WingStation *st, int n, float part) {
    for (int side = 0; side < 2; side++) {
        const float sx = (side == 0) ? 1.0f : -1.0f;
        const int v0 = b->nv;
        const int i0 = b->ni;
        for (int k = 0; k < n; k++) {
            float x = sx * st[k].x;
            float zl = st[k].zLead, zt = st[k].zTrail;
            float y = st[k].yOff, th = st[k].thick;
            // 4-point closed chord ring: leading edge -> upper camber -> trailing edge -> lower camber
            vb_push_v(b, x, y,               zl,                      0.0f,  0.2f,  1.0f, part);
            vb_push_v(b, x, y + th,          zl * 0.64f + zt * 0.36f, 0.0f,  1.0f,  0.0f, part);
            vb_push_v(b, x, y - th * 0.15f,  zt,                      0.0f,  0.0f, -1.0f, part);
            vb_push_v(b, x, y - th * 0.62f,  zl * 0.54f + zt * 0.46f, 0.0f, -1.0f,  0.0f, part);
        }
        for (int k = 0; k < n - 1; k++) {
            for (int p = 0; p < 4; p++) {
                int p2 = (p + 1) & 3;
                uint16_t a0 = (uint16_t) (v0 + k * 4 + p);
                uint16_t a1 = (uint16_t) (v0 + k * 4 + p2);
                uint16_t b0 = (uint16_t) (v0 + (k + 1) * 4 + p);
                uint16_t b1 = (uint16_t) (v0 + (k + 1) * 4 + p2);
                if (side == 0) {
                    vb_tri(b, a0, b0, b1);
                    vb_tri(b, a0, b1, a1);
                } else {
                    vb_tri(b, a0, b1, b0);
                    vb_tri(b, a0, a1, b1);
                }
            }
        }
        // Close wingtip cap cleanly
        uint16_t t0 = (uint16_t) (v0 + (n - 1) * 4);
        if (side == 0) {
            vb_tri(b, t0, t0 + 1, t0 + 2);
            vb_tri(b, t0, t0 + 2, t0 + 3);
        } else {
            vb_tri(b, t0, t0 + 2, t0 + 1);
            vb_tri(b, t0, t0 + 3, t0 + 2);
        }
        vb_recompute_normals(b, v0, i0);
    }
}

static void init_vista(enum Renderer renderer) {
    static struct VistaVertex verts[6000];
    static uint16_t inds[24000];
    struct VistaBuilder b = { verts, inds, 0, 0, 6000, 24000 };

    bgfx_vertex_layout_begin(&sVista.layout, bgfx_get_renderer_type());
    bgfx_vertex_layout_add(&sVista.layout, BGFX_ATTRIB_POSITION, 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
    bgfx_vertex_layout_add(&sVista.layout, BGFX_ATTRIB_NORMAL,   4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
    bgfx_vertex_layout_end(&sVista.layout);

    // 1. MESH_FOOTHILL: Broad organic rolling emerald hills
    {
        b.nv = b.ni = 0;
        vb_add_terrain_grid(&b, 11, 28, foothill_local_y, 0.0f);
        sVista.meshes[VISTA_MESH_FOOTHILL] = finish_vista_mesh(&b);
    }

    // 2. MESH_MOUNTAIN: Sweeping multi-peak craggy alpine mountain massif
    {
        b.nv = b.ni = 0;
        vb_add_terrain_grid(&b, 16, 36, mountain_local_y, 0.0f);
        sVista.meshes[VISTA_MESH_MOUNTAIN] = finish_vista_mesh(&b);
    }

    // 3. MESH_TOAD_HOUSE: Grounded cozy mushroom cottage with flush framed windows, garden trees & smoke
    {
        b.nv = b.ni = 0;
        const float wr[6] = { 0.78f, 0.70f, 0.62f, 0.56f, 0.52f, 0.55f };
        const float wy[6] = { -0.78f, -0.10f, 0.08f, 0.12f, 0.50f, 0.56f };
        vb_add_lathe(&b, wr, wy, 6, 20, 0.0f, 0.0f, 0.0f, 0.0f);
        vb_add_box(&b, 0.0f, 0.24f, 0.545f, 0.125f, 0.165f, 0.028f, 1.0f);
        vb_add_box(&b, 0.0f, 0.085f, 0.585f, 0.155f, 0.025f, 0.050f, 0.0f);
        static const float winAngles[4] = { 0.88f, -0.88f, 2.08f, -2.08f };
        for (int w = 0; w < 4; w++) {
            float wa = winAngles[w];
            vb_add_box_rot(&b, sinf(wa) * 0.535f, 0.31f, cosf(wa) * 0.535f, 0.095f, 0.105f, 0.020f, wa, 1.0f);
            vb_add_box_rot(&b, sinf(wa) * 0.546f, 0.31f, cosf(wa) * 0.546f, 0.072f, 0.082f, 0.014f, wa, 4.0f);
        }
        const float ur[4] = { 0.50f, 0.78f, 0.94f, 0.96f };
        const float uy[4] = { 0.54f, 0.52f, 0.55f, 0.60f };
        vb_add_lathe(&b, ur, uy, 4, 22, 0.0f, 0.0f, 0.0f, 1.0f);
        const float cr[9] = { 0.96f, 1.00f, 0.97f, 0.88f, 0.74f, 0.56f, 0.36f, 0.16f, 0.0f };
        const float cy[9] = { 0.59f, 0.68f, 0.80f, 0.93f, 1.05f, 1.15f, 1.22f, 1.26f, 1.28f };
        vb_add_lathe(&b, cr, cy, 9, 24, 0.0f, 0.0f, 0.0f, 2.0f);
        vb_add_box(&b, 0.38f, 1.18f, -0.18f, 0.072f, 0.17f, 0.072f, 3.0f);
        vb_add_box(&b, 0.38f, 1.35f, -0.18f, 0.090f, 0.025f, 0.090f, 3.0f);
        vb_add_puff(&b, 0.40f, 1.50f, -0.18f, 0.055f, 0.050f, 0.055f, 7, 4, 5.0f);
        vb_add_puff(&b, 0.47f, 1.66f, -0.16f, 0.075f, 0.060f, 0.075f, 7, 4, 5.0f);
        vb_add_puff(&b, 0.56f, 1.84f, -0.14f, 0.095f, 0.068f, 0.095f, 7, 4, 5.0f);
        vb_add_mini_tree(&b, -0.82f, -0.02f,  0.34f, 0.95f, 3.0f, 6.0f);
        vb_add_mini_tree(&b,  0.86f, -0.04f, -0.22f, 0.82f, 3.0f, 6.0f);
        sVista.meshes[VISTA_MESH_TOAD_HOUSE] = finish_vista_mesh(&b);
    }

    // 4. MESH_TOWER: Graceful distant castle watchtower
    {
        b.nv = b.ni = 0;
        const float tr[8] = { 0.58f, 0.50f, 0.43f, 0.38f, 0.36f, 0.45f, 0.46f, 0.39f };
        const float ty[8] = { -0.55f, 0.00f, 0.14f, 0.92f, 1.04f, 1.10f, 1.22f, 1.22f };
        vb_add_lathe(&b, tr, ty, 8, 18, 0.0f, 0.0f, 0.0f, 0.0f);
        const float rr[5] = { 0.52f, 0.42f, 0.28f, 0.13f, 0.0f };
        const float ry[5] = { 1.20f, 1.42f, 1.68f, 1.94f, 2.16f };
        vb_add_lathe(&b, rr, ry, 5, 18, 0.0f, 0.0f, 0.0f, 1.0f);
        vb_add_box(&b, 0.0f, 2.24f, 0.0f, 0.016f, 0.14f, 0.016f, 2.0f);
        vb_add_puff(&b, 0.0f, 2.18f, 0.0f, 0.055f, 0.060f, 0.055f, 8, 4, 2.0f);
        vb_add_box(&b, 0.13f, 2.32f, 0.0f, 0.13f, 0.042f, 0.010f, 2.0f);
        for (int w = 0; w < 4; w++) {
            float wa = (float) w * 1.5707963f;
            vb_add_box_rot(&b, sinf(wa) * 0.385f, 0.80f, cosf(wa) * 0.385f, 0.062f, 0.115f, 0.016f, wa, 4.0f);
        }
        sVista.meshes[VISTA_MESH_TOWER] = finish_vista_mesh(&b);
    }

    // 5. MESH_ISLAND: Multi-tiered organic floating cliff massif + 2 satellite rock chunks + lush grove
    //    (Waterfall is rendered separately in Pass 2 as a true alpha-blended translucent cascade!)
    {
        b.nv = b.ni = 0;
        // Main jagged floating cliff island
        vb_add_crag_island(&b, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.7f, 22, 0.0f, 1.0f);
        // Upper grassy shoulder shelf for asymmetric natural silhouette
        vb_add_crag_island(&b, -0.32f, 0.22f, -0.22f, 0.48f, 0.36f, 0.44f, 2.4f, 14, 0.0f, 1.0f);
        // Two smaller floating satellite rock chunks suspended beside & below the main massif!
        vb_add_crag_island(&b, -1.24f, -0.34f,  0.34f, 0.32f, 0.36f, 0.30f, 4.1f, 12, 0.0f, 1.0f);
        vb_add_crag_island(&b,  1.16f, -0.52f, -0.26f, 0.26f, 0.30f, 0.24f, 5.6f, 12, 0.0f, 1.0f);
        // Organic varied cluster of trees on the plateau & upper terrace (part 3 trunk, part 2 crown)
        vb_add_mini_tree(&b, -0.44f, 0.32f, -0.26f, 1.15f, 3.0f, 2.0f);
        vb_add_mini_tree(&b, -0.18f, 0.32f, -0.34f, 0.88f, 3.0f, 2.0f);
        vb_add_mini_tree(&b,  0.40f, 0.22f,  0.14f, 1.02f, 3.0f, 2.0f);
        vb_add_mini_tree(&b,  0.14f, 0.23f, -0.42f, 0.84f, 3.0f, 2.0f);
        vb_add_mini_tree(&b, -0.42f, 0.21f,  0.28f, 0.78f, 3.0f, 2.0f);
        // Small mossy stone spillway boulders framing the front waterfall outlet (+Z)
        vb_add_puff(&b, -0.22f, 0.16f, 0.90f, 0.12f, 0.09f, 0.11f, 7, 4, 0.0f);
        vb_add_puff(&b,  0.22f, 0.16f, 0.90f, 0.11f, 0.08f, 0.11f, 7, 4, 0.0f);
        sVista.meshes[VISTA_MESH_ISLAND] = finish_vista_mesh(&b);
    }

    // 6. MESH_PYRAMID: Monumental 4-sided Desert Pyramid with golden capstone
    {
        b.nv = b.ni = 0;
        const float pr[3] = { 1.02f, 0.18f, 0.18f };
        const float py[3] = { -0.10f, 0.82f, 0.82f };
        vb_add_lathe(&b, pr, py, 3, 4, 0.0f, 0.0f, 0.0f, 0.0f);
        const float ar[2] = { 0.19f, 0.0f };
        const float ay[2] = { 0.81f, 1.00f };
        vb_add_lathe(&b, ar, ay, 2, 4, 0.0f, 0.0f, 0.0f, 1.0f);
        sVista.meshes[VISTA_MESH_PYRAMID] = finish_vista_mesh(&b);
    }

    // 7. MESH_BALLOON: Graceful striped Hot-Air Balloon
    {
        b.nv = b.ni = 0;
        const float br[10] = { 0.14f, 0.22f, 0.42f, 0.64f, 0.80f, 0.86f, 0.80f, 0.62f, 0.36f, 0.0f };
        const float by[10] = { 0.14f, 0.24f, 0.40f, 0.62f, 0.86f, 1.08f, 1.28f, 1.44f, 1.54f, 1.60f };
        vb_add_lathe(&b, br, by, 10, 22, 0.0f, 0.0f, 0.0f, 0.0f);
        vb_add_box(&b, 0.0f, -0.08f, 0.0f, 0.15f, 0.12f, 0.15f, 1.0f);
        vb_add_box(&b,  0.12f, 0.08f,  0.12f, 0.012f, 0.08f, 0.012f, 1.0f);
        vb_add_box(&b, -0.12f, 0.08f,  0.12f, 0.012f, 0.08f, 0.012f, 1.0f);
        vb_add_box(&b,  0.12f, 0.08f, -0.12f, 0.012f, 0.08f, 0.012f, 1.0f);
        vb_add_box(&b, -0.12f, 0.08f, -0.12f, 0.012f, 0.08f, 0.012f, 1.0f);
        sVista.meshes[VISTA_MESH_BALLOON] = finish_vista_mesh(&b);
    }

    // 8. MESH_AIRSHIP (SKY LEVELS): Sculpted curved wooden galleon with billowing arched sails
    {
        b.nv = b.ni = 0;
        const int hullV0 = b.nv, hullI0 = b.ni;
        const int xSec = 9;
        const float xs[9] = { -1.22f, -1.05f, -0.72f, -0.25f, 0.25f, 0.72f, 1.08f, 1.38f, 1.62f };
        const float bw[9] = {  0.28f,  0.42f,  0.48f,  0.50f, 0.48f, 0.38f, 0.24f, 0.10f, 0.01f };
        const float ky[9] = {  0.18f,  0.02f, -0.10f, -0.14f, -0.12f, -0.06f, 0.06f, 0.20f, 0.34f };
        const float dy[9] = {  0.64f,  0.66f,  0.62f,  0.44f,  0.42f,  0.44f, 0.50f, 0.56f, 0.44f };
        const int profN = 7;
        for (int ix = 0; ix < xSec; ix++) {
            float w = bw[ix], y0 = ky[ix], y1 = dy[ix], ym = 0.5f * (y0 + y1);
            float py[7] = { y1, y1, ym, y0, ym, y1, y1 };
            float pz[7] = { 0.0f, -w * 0.92f, -w * 1.05f, 0.0f, w * 1.05f, w * 0.92f, 0.0f };
            for (int p = 0; p < profN; p++) {
                vb_push_v(&b, xs[ix], py[p], pz[p], 0.0f, 0.0f, 1.0f, 0.0f);
            }
        }
        for (int ix = 0; ix < xSec - 1; ix++) {
            for (int p = 0; p < profN - 1; p++) {
                uint16_t a0 = (uint16_t) (hullV0 + ix * profN + p);
                uint16_t a1 = a0 + 1;
                uint16_t b0 = (uint16_t) (hullV0 + (ix + 1) * profN + p);
                uint16_t b1 = b0 + 1;
                vb_tri(&b, a0, b0, b1);
                vb_tri(&b, a0, b1, a1);
            }
        }
        vb_recompute_normals(&b, hullV0, hullI0);
        vb_add_box_rot(&b, 1.56f, 0.48f, 0.0f, 0.34f, 0.030f, 0.030f, 0.0f, 2.0f);
        vb_add_box(&b, 0.0f, 0.45f,  0.45f, 0.80f, 0.032f, 0.025f, 2.0f);
        vb_add_box(&b, 0.0f, 0.45f, -0.45f, 0.80f, 0.032f, 0.025f, 2.0f);
        vb_add_box(&b, 0.08f, 1.02f, 0.0f, 0.036f, 0.68f, 0.036f, 0.0f);
        vb_add_box(&b, 0.72f, 0.84f, 0.0f, 0.030f, 0.46f, 0.030f, 0.0f);
        const float sailX[2] = { 0.14f, 0.76f };
        const float sailY[2] = { 1.06f, 0.88f };
        const float sailH[2] = { 0.44f, 0.30f };
        const float sailW[2] = { 0.68f, 0.46f };
        for (int sm = 0; sm < 2; sm++) {
            const uint16_t sBase = (uint16_t) b.nv;
            for (int iy = 0; iy <= 4; iy++) {
                float fy = (float) iy / 4.0f;
                float y = sailY[sm] + (fy - 0.5f) * 2.0f * sailH[sm];
                float belly = sinf(fy * 3.14159f) * 0.22f * sailH[sm] * 2.0f;
                for (int iz = 0; iz <= 4; iz++) {
                    float fz = (float) iz / 4.0f;
                    float z = (fz - 0.5f) * 2.0f * sailW[sm];
                    float curve = belly * (0.45f + 0.55f * sinf(fz * 3.14159f));
                    vb_push_v(&b, sailX[sm] + curve, y, z, 1.0f, 0.1f, 0.0f, 1.0f);
                }
            }
            for (int iy = 0; iy < 4; iy++) {
                for (int iz = 0; iz < 4; iz++) {
                    uint16_t a0 = sBase + (uint16_t) (iy * 5 + iz);
                    uint16_t a1 = a0 + 1;
                    uint16_t b0 = a0 + 5;
                    uint16_t b1 = b0 + 1;
                    vb_tri(&b, a0, b0, b1);
                    vb_tri(&b, a0, b1, a1);
                    vb_tri(&b, a0, b1, b0);
                    vb_tri(&b, a0, a1, b1);
                }
            }
        }
        vb_add_box(&b, -0.88f, 0.46f,  0.46f, 0.20f, 0.075f, 0.020f, 4.0f);
        vb_add_box(&b, -0.88f, 0.46f, -0.46f, 0.20f, 0.075f, 0.020f, 4.0f);
        vb_add_box(&b, -1.21f, 0.46f,  0.00f, 0.020f, 0.080f, 0.22f, 4.0f);
        vb_add_box(&b, -1.30f, 0.24f, 0.0f, 0.03f, 0.34f, 0.06f, 2.0f);
        vb_add_box(&b, -1.30f, 0.24f, 0.0f, 0.03f, 0.06f, 0.34f, 2.0f);
        sVista.meshes[VISTA_MESH_AIRSHIP] = finish_vista_mesh(&b);
    }

    // 9. MESH_WATERFALL (Pass 2: true alpha-blended parabolic cascade + outer mist curtain + drifting spray plume!)
    {
        b.nv = b.ni = 0;
        // Main gravity-curved tumbling water curtain (part 0)
        vb_add_waterfall_curtain(&b, 0.0f, 0.14f, 0.90f, 0.15f, 0.30f, 2.55f, 0.42f, 0.09f, 0.0f);
        // Slightly offset outer spray/mist veil billowing around the cascade (part 1)
        vb_add_waterfall_curtain(&b, 0.0f, -0.18f, 0.98f, 0.22f, 0.56f, 2.45f, 0.52f, 0.14f, 1.0f);
        // Crossed translucent mist cloud plumes where the waterfall atomizes into the sky (part 2)
        vb_add_waterfall_curtain(&b, 0.0f, -1.15f, 1.24f, 0.38f, 0.72f, 1.55f, 0.26f, 0.18f, 2.0f);
        sVista.meshes[VISTA_MESH_WATERFALL] = finish_vista_mesh(&b);
    }

    // 10. MESH_FORTRESS: Faithful distant 3D landmark of Level 2 (Stepped Stone Sky Fortress + Central Watchtower!)
    {
        b.nv = b.ni = 0;
        // Craggy floating rocky island foundation (part 0 rock, part 1 grassy plateau)
        vb_add_crag_island(&b, 0.0f, 0.0f, 0.0f, 1.15f, 0.95f, 1.08f, 1.9f, 20, 0.0f, 1.0f);
        // Satellite floating rock fragment beside the fortress cliff
        vb_add_crag_island(&b, 1.38f, -0.35f, 0.25f, 0.28f, 0.32f, 0.26f, 3.3f, 10, 0.0f, 1.0f);
        // Tier 1: Lower broad grey stone fortress bastion & ramparts (part 2 dressed stone)
        vb_add_box(&b,  0.00f, 0.34f,  0.00f, 0.76f, 0.24f, 0.70f, 2.0f);
        // Tier 2: Stepped upper fortress terrace & inner stone ramp (part 2)
        vb_add_box(&b, -0.10f, 0.64f, -0.10f, 0.50f, 0.20f, 0.48f, 2.0f);
        vb_add_box(&b,  0.42f, 0.48f,  0.34f, 0.24f, 0.14f, 0.16f, 2.0f);
        // Iconic tall central square stone Watchtower rising from the upper keep!
        vb_add_box(&b, -0.12f, 1.24f, -0.12f, 0.20f, 0.56f, 0.20f, 2.0f);
        // Flared battlement crown & corner merlons atop the central tower
        vb_add_box(&b, -0.12f, 1.82f, -0.12f, 0.26f, 0.07f, 0.26f, 2.0f);
        vb_add_box(&b, -0.32f, 1.92f, -0.32f, 0.055f, 0.055f, 0.055f, 2.0f);
        vb_add_box(&b,  0.08f, 1.92f, -0.32f, 0.055f, 0.055f, 0.055f, 2.0f);
        vb_add_box(&b, -0.32f, 1.92f,  0.08f, 0.055f, 0.055f, 0.055f, 2.0f);
        vb_add_box(&b,  0.08f, 1.92f,  0.08f, 0.055f, 0.055f, 0.055f, 2.0f);
        // Warm glowing fortress slit windows (part 4)
        vb_add_box(&b, -0.12f, 1.44f,  0.09f, 0.045f, 0.11f, 0.015f, 4.0f);
        vb_add_box(&b, -0.12f, 1.44f, -0.33f, 0.045f, 0.11f, 0.015f, 4.0f);
        vb_add_box(&b,  0.09f, 1.44f, -0.12f, 0.015f, 0.11f, 0.045f, 4.0f);
        vb_add_box(&b, -0.33f, 1.44f, -0.12f, 0.015f, 0.11f, 0.045f, 4.0f);
        // Warm wooden bridge/walkway accent & corner parapet (part 3)
        vb_add_box(&b,  0.54f, 0.56f, -0.24f, 0.18f, 0.035f, 0.12f, 3.0f);
        // Small trees growing on the lower grassy cliff ledge (part 3 trunk, part 5 foliage)
        vb_add_mini_tree(&b, -0.78f, 0.18f,  0.44f, 0.72f, 3.0f, 5.0f);
        vb_add_mini_tree(&b,  0.74f, 0.18f, -0.46f, 0.65f, 3.0f, 5.0f);
        sVista.meshes[VISTA_MESH_FORTRESS] = finish_vista_mesh(&b);
    }

    // 11. MESH_CASTLE: Faithful distant silhouette of the Royal Castle (seen across the valley from Level 1!)
    {
        b.nv = b.ni = 0;
        // Deep grounded white-stone castle foundation & main hall body (part 0)
        vb_add_box(&b,  0.00f, 0.18f,  0.00f, 0.92f, 0.58f, 0.52f, 0.0f);
        // Lower front portico / grand stained-glass facade gable (part 0)
        vb_add_box(&b,  0.00f, 0.36f,  0.44f, 0.34f, 0.42f, 0.22f, 0.0f);
        // Main hall pitched crimson roofs (part 1)
        vb_add_box(&b,  0.00f, 0.86f,  0.00f, 0.86f, 0.14f, 0.44f, 1.0f);
        // Iconic tall central cylindrical keep tower & towering steep crimson spire!
        const float ctR[5] = { 0.34f, 0.30f, 0.28f, 0.34f, 0.29f };
        const float ctY[5] = { 0.45f, 0.90f, 1.48f, 1.54f, 1.62f };
        vb_add_lathe(&b, ctR, ctY, 5, 16, 0.0f, 0.0f, 0.0f, 0.0f);
        const float crR[4] = { 0.37f, 0.25f, 0.11f, 0.0f };
        const float crY[4] = { 1.60f, 1.92f, 2.24f, 2.48f };
        vb_add_lathe(&b, crR, crY, 4, 16, 0.0f, 0.0f, 0.0f, 1.0f);
        vb_add_puff(&b, 0.0f, 2.52f, 0.0f, 0.048f, 0.055f, 0.048f, 8, 4, 2.0f);
        // Twin flanking corner turret towers with crimson conical roofs
        const float tx[2] = { -0.92f, 0.92f };
        for (int k = 0; k < 2; k++) {
            const float stR[4] = { 0.32f, 0.28f, 0.26f, 0.30f };
            const float stY[4] = { -0.42f, 0.10f, 0.86f, 0.92f };
            vb_add_lathe(&b, stR, stY, 4, 14, tx[k], 0.0f, 0.20f, 0.0f);
            const float srR[3] = { 0.34f, 0.18f, 0.0f };
            const float srY[3] = { 0.90f, 1.24f, 1.54f };
            vb_add_lathe(&b, srR, srY, 3, 14, tx[k], 0.0f, 0.20f, 1.0f);
            vb_add_puff(&b, tx[k], 1.58f, 0.20f, 0.038f, 0.042f, 0.038f, 7, 4, 2.0f);
        }
        // Warm glowing arched windows & stained-glass medallion (part 4)
        vb_add_box(&b,  0.00f, 0.56f, 0.67f, 0.13f, 0.14f, 0.02f, 4.0f);
        vb_add_box(&b, -0.52f, 0.44f, 0.53f, 0.08f, 0.11f, 0.02f, 4.0f);
        vb_add_box(&b,  0.52f, 0.44f, 0.53f, 0.08f, 0.11f, 0.02f, 4.0f);
        vb_add_box(&b,  0.00f, 1.28f, 0.30f, 0.06f, 0.11f, 0.02f, 4.0f);
        sVista.meshes[VISTA_MESH_CASTLE] = finish_vista_mesh(&b);
    }

    // 12. MESH_SPIRAL_PEAK: Distant Level 1 terraced spiral mountain landmark (seen from Level 2!)
    {
        b.nv = b.ni = 0;
        vb_add_terrain_grid(&b, 14, 32, spiral_peak_local_y, 0.0f);
        sVista.meshes[VISTA_MESH_SPIRAL_PEAK] = finish_vista_mesh(&b);
    }

    // 13. MESH_SEA: True 3D distant ocean plane (higher radial tessellation for rolling 3D wave swells!)
    {
        b.nv = b.ni = 0;
        vb_add_terrain_grid(&b, 18, 48, sea_flat_y, 0.0f);
        sVista.meshes[VISTA_MESH_SEA] = finish_vista_mesh(&b);
    }

    // 14. MESH_BIRD: Stylized Mario-world 3D bird (plump round body, big friendly head, crest tuft,
    //     glossy 3D button eyes, plump golden beak, broad fan tail, full swept wings & sturdy 3D feet!)
    {
        b.nv = b.ni = 0;
        // Part 0: Plump round chest & cute oversized head (+Z forward)
        const float bz[8]  = { -0.58f, -0.34f, -0.04f,  0.22f,  0.34f,  0.48f,  0.62f,  0.72f };
        const float brx[8] = {  0.07f,  0.25f,  0.35f,  0.31f,  0.22f,  0.23f,  0.17f,  0.001f };
        const float bry[8] = {  0.06f,  0.23f,  0.31f,  0.28f,  0.21f,  0.22f,  0.16f,  0.001f };
        const float byc[8] = {  0.04f,  0.03f,  0.02f,  0.05f,  0.15f,  0.21f,  0.20f,  0.18f };
        vb_add_z_loft(&b, bz, brx, bry, byc, 8, 12, 0.0f);
        // Playful Mario-style head feather crest / tuft atop the crown (part 0)
        vb_add_puff(&b, 0.0f, 0.43f, 0.44f, 0.055f, 0.095f, 0.085f, 7, 4, 0.0f);
        vb_add_puff(&b, 0.0f, 0.40f, 0.35f, 0.045f, 0.075f, 0.070f, 6, 4, 0.0f);
        // Part 1: Cute plump golden-orange 3D beak
        const float kz[3]  = { 0.62f, 0.80f, 0.98f };
        const float krx[3] = { 0.105f, 0.058f, 0.001f };
        const float kry[3] = { 0.085f, 0.045f, 0.001f };
        const float kyc[3] = { 0.185f, 0.165f, 0.135f };
        vb_add_z_loft(&b, kz, krx, kry, kyc, 3, 8, 1.0f);
        // Part 2: Broad cute feathered fan tail
        const float tz[4]  = { -0.44f, -0.70f, -1.00f, -1.16f };
        const float trx[4] = {  0.18f,  0.34f,  0.48f,  0.40f };
        const float try_[4]= {  0.055f, 0.038f, 0.022f, 0.010f };
        const float tyc[4] = {  0.05f,  0.07f,  0.09f,  0.09f };
        vb_add_z_loft(&b, tz, trx, try_, tyc, 4, 8, 2.0f);
        // Part 3: Full stylized solid 3D wings
        static const struct WingStation bw[6] = {
            { 0.14f,  0.32f, -0.32f,  0.05f, 0.105f },
            { 0.52f,  0.40f, -0.26f,  0.09f, 0.088f },
            { 0.94f,  0.38f, -0.20f,  0.08f, 0.068f },
            { 1.32f,  0.22f, -0.22f,  0.03f, 0.050f },
            { 1.62f, -0.02f, -0.26f, -0.01f, 0.032f },
            { 1.84f, -0.20f, -0.32f, -0.03f, 0.016f },
        };
        vb_add_wing_pair(&b, bw, 6, 3.0f);
        // Part 4: Sturdy golden-orange 3D legs + feet (y=0.0 at bottom of soles!)
        vb_add_box(&b, -0.12f, 0.15f,  0.02f, 0.034f, 0.15f, 0.034f, 4.0f);
        vb_add_box(&b,  0.12f, 0.15f,  0.02f, 0.034f, 0.15f, 0.034f, 4.0f);
        vb_add_box(&b, -0.12f, 0.022f, 0.10f, 0.065f, 0.022f, 0.12f, 4.0f);
        vb_add_box(&b,  0.12f, 0.022f, 0.10f, 0.065f, 0.022f, 0.12f, 4.0f);
        // Part 5: Expressive glossy black 3D button eyes on both sides of the round head!
        vb_add_puff(&b, -0.175f, 0.25f, 0.52f, 0.056f, 0.066f, 0.056f, 8, 5, 5.0f);
        vb_add_puff(&b,  0.175f, 0.25f, 0.52f, 0.056f, 0.066f, 0.056f, 8, 5, 5.0f);
        sVista.meshes[VISTA_MESH_BIRD] = finish_vista_mesh(&b);
    }

    // 15. MESH_BAT: Sculpted 3D nocturnal bat (compact furry body, pointed ears & scalloped leathery wings!)
    {
        b.nv = b.ni = 0;
        // Part 0: Compact furry bat torso & round head
        const float bz[6]  = { -0.38f, -0.18f,  0.06f,  0.24f,  0.36f,  0.44f };
        const float brx[6] = {  0.03f,  0.14f,  0.19f,  0.15f,  0.11f,  0.001f };
        const float bry[6] = {  0.03f,  0.13f,  0.17f,  0.15f,  0.10f,  0.001f };
        const float byc[6] = {  0.00f,  0.00f,  0.00f,  0.04f,  0.04f,  0.02f };
        vb_add_z_loft(&b, bz, brx, bry, byc, 6, 8, 0.0f);
        // Part 1: Twin pointed nocturnal bat ears atop head
        const float er[3] = { 0.052f, 0.028f, 0.001f };
        const float ey[3] = { 0.12f,  0.24f,  0.37f };
        vb_add_lathe(&b, er, ey, 3, 6, -0.095f, 0.0f, 0.24f, 1.0f);
        vb_add_lathe(&b, er, ey, 3, 6,  0.095f, 0.0f, 0.24f, 1.0f);
        // Part 2: Scalloped leathery bat wings (concave membrane bays between wing fingers + wrist thumb spur!)
        static const struct WingStation batw[8] = {
            { 0.08f,  0.20f, -0.24f,  0.01f, 0.044f },
            { 0.34f,  0.30f, -0.08f,  0.05f, 0.034f }, // inner bay scallop
            { 0.56f,  0.38f, -0.34f,  0.06f, 0.030f }, // finger 1 peak + wrist thumb spur
            { 0.80f,  0.30f, -0.10f,  0.04f, 0.024f }, // middle bay scallop
            { 1.04f,  0.22f, -0.32f,  0.02f, 0.020f }, // finger 2 peak
            { 1.28f,  0.10f, -0.10f, -0.01f, 0.015f }, // outer bay scallop
            { 1.48f, -0.04f, -0.24f, -0.03f, 0.011f }, // finger 3 peak
            { 1.62f, -0.16f, -0.22f, -0.05f, 0.005f }, // pointed bat wingtip
        };
        vb_add_wing_pair(&b, batw, 8, 2.0f);
        sVista.meshes[VISTA_MESH_BAT] = finish_vista_mesh(&b);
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
    sVista.uniform = new_uniform("u_vista", 8);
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

static void submit_vista_mesh_state(enum VistaMeshId id, const struct VistaInstance *list, int count,
                                    const float u[8][4], uint64_t state) {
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
    bgfx_set_uniform(sVista.uniform, u, 8);
    bgfx_set_state(state, 0);
    bgfx_submit(sView, sVista.program, 0, BGFX_DISCARD_ALL);
}

static void submit_vista_opaque(enum VistaMeshId id, const struct VistaInstance *list, int count, const float u[8][4]) {
    submit_vista_mesh_state(id, list, count, u,
        BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_CULL_CW | BGFX_STATE_MSAA);
}

static void submit_vista_translucent(enum VistaMeshId id, const struct VistaInstance *list, int count, const float u[8][4]) {
    submit_vista_mesh_state(id, list, count, u,
        BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_BLEND_ALPHA | BGFX_STATE_MSAA);
}

// Draws the true 3D "World Beyond" distant scenery in two passes (opaque landmarks + translucent
// alpha-blended waterfalls & spray mist), using the exact live sky/weather uniforms from sky.sh!
static void draw_world_beyond(const float sky_u[13][4]) {
    const struct SceneEffects *scene = &gSceneEffects;
    const struct SceneDay *day = &scene->day;
    if (!sVista.ready || !scene->valid || scene->underwater || scene->vista_biome <= 0) {
        return;
    }
    if (!configTrees && !configHaze && !configClouds) {
        return;
    }

    const int biome = scene->vista_biome;
    const int lvl   = scene->vista_level;
    const float t = scene->particles.time;
    const float night = sky_u[1][3];
    const float storm = sky_u[0][1];
    const float snows = sky_u[0][2];
    const float warm  = sky_u[8][3];
    const float bright = day->active ? day->bright : 1.0f;

    const float sky_center = sky_u[0][0];
    const float camX = scene->camera[0];
    const float camY = scene->camera[1];
    const float camZ = scene->camera[2];
    const float hazeDim = storm_dims(scene->haze_color);
    const bool has3dSea = (biome == 1 || biome == 2 || biome == 6);
    const float seaY = fminf(scene->vista_sea_y, camY - 180.0f);
    float u[8][4] = { { 0 } };
    for (int i = 0; i < 3; i++) {
        u[0][i] = sky_u[2][i]; // exact HORIZON.rgb
        u[1][i] = sky_u[1][i]; // exact TOP.rgb
        u[2][i] = day->active ? day->under[i] : (i == 0 ? 0.66f : i == 1 ? 0.74f : 0.88f);
        u[3][i] = sky_u[4][i]; // exact HAZE.rgb
        u[4][i] = day->active ? day->sun[i] : scene->day.light_from[i];
        u[7][i] = scene->haze_color[i] * hazeDim;
    }
    u[0][3] = night;
    u[1][3] = storm;
    u[2][3] = warm;
    u[3][3] = snows;
    u[4][3] = bright;
    u[5][0] = fminf(fmaxf(scene->wetness, 0.0f), 1.0f);
    u[5][1] = fminf(fmaxf(scene->cloud_cover, 0.0f), 1.0f);
    u[5][2] = t;
    u[5][3] = (float) biome;
    u[7][3] = configHaze ? scene->haze_density : 0.0f;

    // u[6]: (has3dSea ? seaY : sky_center), clip_lp, shore_mist, has3dSea
    // When has3dSea is active (Castle, BOB, TTM, THI), the real 3D ocean disk at y=seaY handles the
    // waterline physically via depth buffer — ZERO screen-space pitch sliding ever!
    if (has3dSea) {
        u[6][0] = seaY;
        u[6][1] = -10.0f;
        u[6][2] = 0.0f;
        u[6][3] = 1.0f;
    } else if (biome == 5) {
        u[6][0] = sky_center;
        u[6][1] = -0.05f;
        u[6][2] = 0.70f;
        u[6][3] = 0.0f;
    } else if (biome == 4) {
        u[6][0] = sky_center;
        u[6][1] = -0.20f;
        u[6][2] = 0.50f;
        u[6][3] = 0.0f;
    } else {
        u[6][0] = sky_center;
        u[6][1] = -10.0f;
        u[6][2] = 0.0f;
        u[6][3] = 0.0f;
    }

    // Hot-air balloons only fly in calm daytime / golden-hour skies (descend & hide in rain, snow & night!)
    float badWeather  = fminf(1.0f, storm * 1.15f + u[5][0] * 0.85f + snows * 1.25f);
    float weatherHide = fminf(fmaxf((badWeather - 0.14f) / 0.34f, 0.0f), 1.0f);
    float nightHide   = fminf(fmaxf((night - 0.08f) / 0.36f, 0.0f), 1.0f);
    float balloonVis  = (1.0f - weatherHide) * (1.0f - nightHide);
    balloonVis = balloonVis * balloonVis * (3.0f - 2.0f * balloonVis);

    struct VistaInstance foothills[32], mountains[40], houses[32], towers[24], islands[24];
    struct VistaInstance pyramids[24], balloons[12], ships[4], waterfalls[24];
    struct VistaInstance fortresses[4], castles[4], spiralPeaks[4], seaDisk[1];
    int nFoot = 0, nMtn = 0, nHouses = 0, nTowers = 0, nIslands = 0;
    int nPyramids = 0, nBalloons = 0, nShips = 0, nFalls = 0;
    int nFort = 0, nCastle = 0, nSpiral = 0, nSea = 0;

    if (has3dSea) {
        // Real 3D distant ocean extending smoothly out to the horizon at exact world Y = seaY!
        vista_push(seaDisk, &nSea, camX, seaY, camZ, 104000.0f, 1.0f, 0.0f, 0.0f, 0.0f,
                   0.04f, 0.28f, 0.62f, 11, 0.72f, 0.88f, 0.98f, 0.0f);
    }

    if (biome == 1 || biome == 2) {
        // === BIOME 1 (CASTLE GROUNDS) & BIOME 2 (LEVEL 1 — BOB-OMB BATTLEFIELD) ===
        // All hills, mountains, villages & landmarks sit physically rooted in world space at y=seaY!
        // Zero pitch wobble, zero rising water when tilting the camera!

        // 1. Far Majestic Multi-Peak Alpine Mountain Range (deep atmospheric tier)
        const int mtnCount = 16;
        for (int k = 0; k < mtnCount; k++) {
            float a = (float) k * (6.2831853f / (float) mtnCount) + 0.14f * sinf((float) k * 2.3f);
            float dist = 44500.0f + 8500.0f * (0.5f + 0.5f * sinf((float) k * 1.9f + 0.5f));
            float sXZ  = 16800.0f + 4800.0f * (0.5f + 0.5f * cosf((float) k * 2.7f));
            float sY   = (biome == 1 ? 11200.0f : 10800.0f) + 3800.0f * (0.5f + 0.5f * sinf((float) k * 3.1f + 0.9f));
            float baseY = seaY - 400.0f;
            float snowAmt = (sY > 12000.0f) ? 1.0f : 0.48f;
            float tone = 0.5f + 0.5f * sinf((float) k * 1.7f);
            vista_push(mountains, &nMtn, cosf(a) * dist, baseY, sinf(a) * dist, sXZ, sY, a + 0.7f * k, 0.0f, 0.0f,
                       0.22f + 0.06f * tone, 0.36f + 0.06f * tone, 0.22f + 0.05f * tone, 0,
                       0.38f + 0.05f * tone, 0.38f + 0.04f * tone, 0.40f + 0.05f * tone, snowAmt);
        }

        // 2. Mid-Distance Wooded Mountain Ridges (bridges foothills -> alpine peaks smoothly!)
        const int midCount = 10;
        for (int k = 0; k < midCount; k++) {
            float a = (float) k * (6.2831853f / (float) midCount) + 0.31f;
            float dist = 33000.0f + 4400.0f * (0.5f + 0.5f * cosf((float) k * 2.4f));
            float sXZ  = 13200.0f + 3200.0f * (0.5f + 0.5f * sinf((float) k * 1.9f));
            float sY   = (biome == 1 ? 7400.0f : 7200.0f) + 1800.0f * (0.5f + 0.5f * sinf((float) k * 2.7f));
            float baseY = seaY - 300.0f;
            float tone = 0.5f + 0.5f * cosf((float) k * 1.5f);
            vista_push(mountains, &nMtn, cosf(a) * dist, baseY, sinf(a) * dist, sXZ, sY, a + 1.1f * k, 0.0f, 0.0f,
                       0.20f + 0.05f * tone, 0.42f + 0.06f * tone, 0.17f + 0.04f * tone, 0,
                       0.37f, 0.36f, 0.35f, 0.0f);
        }

        // 3. Broad Rolling Emerald Foothills rising physically out of the sea/valley
        const int footCount = 14;
        for (int k = 0; k < footCount; k++) {
            float a = (float) k * (6.2831853f / (float) footCount) + 0.16f * cosf((float) k * 1.5f);
            float dist = (biome == 1 ? 21800.0f : 25500.0f) + 3400.0f * (0.5f + 0.5f * cosf((float) k * 2.1f));
            float sXZ  = (biome == 1 ? 9000.0f : 10200.0f) + 2200.0f * (0.5f + 0.5f * sinf((float) k * 1.7f));
            float sY   = (biome == 1 ? 4750.0f : 4850.0f) + 950.0f * (0.5f + 0.5f * cosf((float) k * 2.9f));
            float baseY = seaY - 180.0f;
            float v = 0.5f + 0.5f * sinf((float) k * 2.3f);
            vista_push(foothills, &nFoot, cosf(a) * dist, baseY, sinf(a) * dist, sXZ, sY, a + 0.4f, 0.0f, 0.0f,
                       0.19f + 0.05f * v, 0.50f + 0.06f * v, 0.12f + 0.03f * v, 7,
                       0.34f, 0.30f, 0.22f, 0.0f);
        }

        // 4. Grounded Mushroom Village Clusters
        static const float toadCols[4][3] = {
            { 0.78f, 0.22f, 0.20f }, { 0.22f, 0.46f, 0.76f },
            { 0.84f, 0.66f, 0.24f }, { 0.28f, 0.60f, 0.36f },
        };
        static const int villageHillsCastle[3] = { 1, 5, 11 };
        static const int villageHillsOther[2]  = { 2, 9 };
        const int *vHills = (biome == 1) ? villageHillsCastle : villageHillsOther;
        const int nClusters = (biome == 1) ? 3 : 2;
        static const float cOffX[3] = { -0.02f,  0.12f, -0.13f };
        static const float cOffZ[3] = {  0.01f, -0.06f,  0.07f };
        for (int c = 0; c < nClusters; c++) {
            int hi = vHills[c];
            if (hi >= nFoot) continue;
            const struct VistaInstance *hill = &foothills[hi];
            int housesInHamlet = (biome == 1) ? 3 : 2;
            for (int h = 0; h < housesInHamlet; h++) {
                float wx, wy, wz;
                foothill_point_world(hill, cOffX[h], cOffZ[h], &wx, &wy, &wz);
                float sc = 470.0f + 65.0f * (float) ((c + h) % 3);
                float faceYaw = atan2f(-wx, -wz) + 0.35f * (float) (h - 1);
                const float *tc = toadCols[(c * 3 + h) % 4];
                vista_push(houses, &nHouses, wx, wy - sc * 0.14f, wz, sc, sc, faceYaw, 0.0f, 0.0f,
                           tc[0], tc[1], tc[2], 1, 0.96f, 0.94f, 0.90f, (float) (c * 3 + h));
            }
        }

        // 5. Graceful Outpost Watchtowers (grounded on hill crests)
        static const int towerHillsCastle[4] = { 3, 7, 9, 13 };
        static const int towerHillsOther[2]  = { 0, 5 };
        const int *tHills = (biome == 1) ? towerHillsCastle : towerHillsOther;
        const int nT = (biome == 1) ? 4 : 2;
        for (int k = 0; k < nT; k++) {
            int hi = tHills[k];
            if (hi >= nFoot) continue;
            const struct VistaInstance *hill = &foothills[hi];
            float wx, wy, wz;
            foothill_point_world(hill, 0.02f, -0.02f, &wx, &wy, &wz);
            float sc = 560.0f + 85.0f * (float) (k & 1);
            bool redRoof = (k % 2 == 0);
            vista_push(towers, &nTowers, wx, wy - sc * 0.14f, wz, sc, sc * 1.18f, atan2f(-wx, -wz), 0.0f, 0.0f,
                       redRoof ? 0.74f : 0.24f, redRoof ? 0.25f : 0.44f, redRoof ? 0.22f : 0.74f, 2,
                       0.94f, 0.80f, 0.32f, 0.0f);
        }

        // 6. Calm-day Hot-Air Balloons (hide smoothly during rain, snow & night!)
        if (balloonVis > 0.02f) {
            static const float balP[3][3] = { { 0.82f, 0.26f, 0.24f }, { 0.24f, 0.50f, 0.80f }, { 0.86f, 0.68f, 0.22f } };
            static const float balA[3][3] = { { 0.95f, 0.88f, 0.68f }, { 0.94f, 0.94f, 0.90f }, { 0.76f, 0.30f, 0.42f } };
            const int nBal = (biome == 1) ? 3 : 2;
            const float dropY = (1.0f - balloonVis) * 6200.0f;
            for (int k = 0; k < nBal; k++) {
                float a = t * (0.006f + 0.002f * k) * ((k & 1) ? -1.0f : 1.0f) + (float) k * 2.15f + 0.45f;
                float dist = 26000.0f + 4200.0f * (float) k;
                float by = (biome == 1 ? 7400.0f : 8200.0f) + 1150.0f * (float) k - dropY;
                float sc = (520.0f + 75.0f * (float) k) * (0.65f + 0.35f * balloonVis);
                vista_push(balloons, &nBalloons, cosf(a) * dist, by, sinf(a) * dist, sc, sc, a,
                           110.0f * balloonVis, (float) k * 2.3f,
                           balP[k][0], balP[k][1], balP[k][2], 5, balA[k][0], balA[k][1], balA[k][2], 0.0f);
            }
        }

        // 7. WORLD-CONNECTING DISTANT LANDMARKS!
        if (lvl == 1) {
            const float a = -1.18f;
            const float dist = 44500.0f;
            const float iy = 14800.0f;
            const float sc = 2650.0f;
            const float ix = cosf(a) * dist, iz = sinf(a) * dist;
            const float faceYaw = atan2f(-ix, -iz);
            vista_push(islands, &nIslands, ix, iy, iz, sc, sc * 0.90f, faceYaw, 85.0f, 0.9f,
                       0.24f, 0.52f, 0.20f, 3, 0.46f, 0.42f, 0.38f, 0.0f);
            vista_push(waterfalls, &nFalls, ix, iy, iz, sc, sc * 0.90f, faceYaw, 85.0f, 0.9f,
                       0.72f, 0.88f, 0.98f, 8, 0.96f, 0.98f, 1.00f, 0.82f);
        } else if (lvl == 2) {
            // (A) High & distant in the clouds: Level 2 Stone Sky Fortress with cascading waterfall!
            {
                const float a = -2.25f;
                const float dist = 38500.0f;
                const float fy = 12600.0f;
                const float sc = 2750.0f;
                const float fx = cosf(a) * dist, fz = sinf(a) * dist;
                const float faceYaw = atan2f(-fx, -fz) + 0.35f;
                vista_push(fortresses, &nFort, fx, fy, fz, sc, sc * 0.95f, faceYaw, 75.0f, 1.2f,
                           0.62f, 0.63f, 0.66f, 9, 0.46f, 0.42f, 0.38f, 0.0f);
                vista_push(waterfalls, &nFalls, fx, fy, fz, sc * 1.10f, sc * 0.95f, faceYaw - 0.55f, 75.0f, 1.2f,
                           0.74f, 0.89f, 0.98f, 8, 0.96f, 0.98f, 1.00f, 0.85f);
            }
            // (B) Across the opposite emerald valley: distant white spires & crimson roofs of the Royal Castle!
            if (nFoot > 11) {
                float wx, wy, wz;
                foothill_point_world(&foothills[11], 0.0f, 0.0f, &wx, &wy, &wz);
                const float sc = 1020.0f;
                vista_push(castles, &nCastle, wx, wy - sc * 0.10f, wz, sc, sc * 1.05f, atan2f(-wx, -wz), 0.0f, 0.0f,
                           0.78f, 0.24f, 0.22f, 10, 0.95f, 0.82f, 0.34f, 0.0f);
            }
        }
    } else if (biome == 6) {
        // === BIOME 6 (TTM & THI): OCEAN ARCHIPELAGO RISING PHYSICALLY OUT OF THE 3D SEA AT y=seaY ===
        // 100% locked in 3D world space — tilting Mario's camera NEVER moves the water on the islands!
        const bool isTiny = (lvl == 5 && scene->vista_sea_y > -1500.0f);
        const float hScale = isTiny ? 0.65f : 1.0f;
        static const float islAng[7]  = { 0.28f, 1.18f, 2.15f, 3.05f, 4.02f, 4.95f, 5.78f };
        static const float islDist[7] = { 38000.0f, 45000.0f, 36000.0f, 49000.0f, 41000.0f, 47000.0f, 42000.0f };
        static const float islW[7]    = { 12500.0f, 15500.0f, 10800.0f, 16800.0f, 13200.0f, 14800.0f, 11600.0f };
        static const float islH[7]    = {  6400.0f,  9200.0f,  5600.0f, 10400.0f,  7400.0f,  8600.0f,  6000.0f };
        for (int k = 0; k < 7; k++) {
            float a = islAng[k];
            float dist = islDist[k];
            float h = islH[k] * hScale;
            float w = islW[k];
            float snowAmt = (islH[k] > 8800.0f) ? 0.78f : 0.0f;
            float tone = 0.5f + 0.5f * sinf((float) k * 1.9f);
            float ix = cosf(a) * dist, iz = sinf(a) * dist;
            if (lvl == 5 && k == 3) {
                h = 11500.0f * hScale;
                snowAmt = 0.35f;
                float faceYaw = atan2f(-ix, -iz);
                vista_push(waterfalls, &nFalls, ix, seaY + h * 0.58f, iz, w * 0.24f, h * 0.26f, faceYaw, 0.0f, 0.0f,
                           0.72f, 0.88f, 0.98f, 8, 0.96f, 0.98f, 1.00f, 0.78f);
            }
            vista_push(mountains, &nMtn, ix, seaY - 350.0f, iz, w, h, a + 0.8f * k, 0.0f, 0.0f,
                       0.18f + 0.05f * tone, 0.48f + 0.06f * tone, 0.22f + 0.05f * tone, 0,
                       0.34f + 0.04f * tone, 0.40f + 0.04f * tone, 0.42f + 0.05f * tone, snowAmt);
        }
        // Subtle distant high floating island with waterfall far over the open sea
        {
            const float a = -0.82f;
            const float dist = 46000.0f;
            const float iy = seaY + 14800.0f * hScale;
            const float sc = 2400.0f;
            const float ix = cosf(a) * dist, iz = sinf(a) * dist;
            const float faceYaw = atan2f(-ix, -iz);
            vista_push(islands, &nIslands, ix, iy, iz, sc, sc * 0.88f, faceYaw, 85.0f, 1.5f,
                       0.22f, 0.52f, 0.20f, 3, 0.46f, 0.42f, 0.38f, 0.0f);
            vista_push(waterfalls, &nFalls, ix, iy, iz, sc, sc * 0.88f, faceYaw, 85.0f, 1.5f,
                       0.72f, 0.88f, 0.98f, 8, 0.96f, 0.98f, 1.00f, 0.80f);
        }
        if (balloonVis > 0.02f) {
            static const float bp[2][3] = { { 0.84f, 0.26f, 0.24f }, { 0.24f, 0.52f, 0.82f } };
            const float dropY = (1.0f - balloonVis) * 5600.0f;
            for (int k = 0; k < 2; k++) {
                float a = t * 0.006f * (k == 0 ? 1.0f : -1.0f) + (float) k * 3.1f + 0.7f;
                float dist = 30000.0f + 5000.0f * (float) k;
                float sc = 560.0f * (0.65f + 0.35f * balloonVis);
                vista_push(balloons, &nBalloons, cosf(a) * dist, seaY + (7800.0f + 1400.0f * (float) k) * hScale - dropY,
                           sinf(a) * dist, sc, sc, a, 110.0f * balloonVis, (float) k * 2.1f,
                           bp[k][0], bp[k][1], bp[k][2], 5, 0.95f, 0.94f, 0.90f, 0.0f);
            }
        }
    } else if (biome == 3) {
        // === BIOME 3 (WF, RR, TOTWC, WMOTR): FLOATING SKY KINGDOM ABOVE THE CLOUDS ===
        const float skyRefY = camY * 0.75f;
        for (int k = 0; k < 10; k++) {
            float a = (float) k * (6.2831853f / 10.0f) + 0.16f * sinf((float) k * 3.0f);
            float dist = 21500.0f + 7800.0f * (float) (k % 3);
            float iy = skyRefY + 600.0f + 2150.0f * (float) (k % 4) - 900.0f;
            float sc = 1750.0f + 620.0f * (float) (k % 3);
            float bobP = (float) k * 1.4f;
            float ix = camX + cosf(a) * dist, iz = camZ + sinf(a) * dist;
            float faceYaw = atan2f(camX - ix, camZ - iz) + 0.4f * sinf((float) k * 2.1f);
            vista_push(islands, &nIslands, ix, iy, iz, sc, sc * 0.90f, faceYaw, 95.0f, bobP,
                       0.24f, 0.56f, 0.20f, 3, 0.48f, 0.41f, 0.34f, 0.0f);
            if (k % 2 == 0) {
                vista_push(waterfalls, &nFalls, ix, iy, iz, sc, sc * 0.90f, faceYaw, 95.0f, bobP,
                           0.74f, 0.90f, 0.98f, 8, 0.96f, 0.98f, 1.00f, 0.92f);
            }
            if (k % 4 == 0) {
                vista_push(towers, &nTowers, ix, iy + sc * 0.24f, iz, sc * 0.32f, sc * 0.42f, faceYaw, 95.0f, bobP,
                           0.76f, 0.26f, 0.24f, 2, 0.94f, 0.80f, 0.32f, 0.0f);
            } else if (k % 4 == 2) {
                vista_push(houses, &nHouses, ix, iy + sc * 0.24f, iz, sc * 0.30f, sc * 0.30f, faceYaw, 95.0f, bobP,
                           (k & 1) ? 0.78f : 0.22f, (k & 1) ? 0.22f : 0.48f, (k & 1) ? 0.20f : 0.78f, 1,
                           0.96f, 0.94f, 0.90f, (float) k);
            }
        }
        if (lvl == 3) {
            const float a = 0.92f;
            const float dist = 38000.0f;
            vista_push(spiralPeaks, &nSpiral, camX + cosf(a) * dist, skyRefY - 7200.0f, camZ + sinf(a) * dist,
                       12500.0f, 7600.0f, a, 0.0f, 0.0f,
                       0.22f, 0.50f, 0.16f, 7, 0.38f, 0.32f, 0.24f, 0.0f);
        }
        for (int k = 0; k < 2; k++) {
            float a = t * (0.011f + 0.003f * k) * (k == 0 ? 1.0f : -1.0f) + (float) k * 3.14f + 0.8f;
            float dist = 22500.0f + 5600.0f * (float) k;
            vista_push(ships, &nShips, camX + cosf(a) * dist, skyRefY + 2400.0f + 1400.0f * (float) k, camZ + sinf(a) * dist,
                       1250.0f, 1250.0f, k == 0 ? -a : -a + 3.14159f, 105.0f, (float) k * 2.0f,
                       0.44f, 0.28f, 0.16f, 6, 0.80f, 0.24f, 0.22f, 0.0f);
        }
        if (balloonVis > 0.02f) {
            static const float bp[3][3] = { { 0.84f, 0.26f, 0.24f }, { 0.24f, 0.52f, 0.82f }, { 0.88f, 0.70f, 0.22f } };
            const float dropY = (1.0f - balloonVis) * 5200.0f;
            for (int k = 0; k < 3; k++) {
                float a = t * 0.008f * ((k & 1) ? -1.0f : 1.0f) + (float) k * 2.1f;
                float dist = 19500.0f + 4200.0f * (float) k;
                float sc = 540.0f * (0.65f + 0.35f * balloonVis);
                vista_push(balloons, &nBalloons, camX + cosf(a) * dist, skyRefY + 2600.0f + 950.0f * (float) k - dropY,
                           camZ + sinf(a) * dist, sc, sc, a, 120.0f * balloonVis, (float) k * 1.8f,
                           bp[k][0], bp[k][1], bp[k][2], 5, 0.95f, 0.94f, 0.90f, 0.0f);
            }
        }
    } else if (biome == 4) {
        // === BIOME 4 (CCM & SL): SNOWY ALPINE PEAKS & WINTER COTTAGES (pure camY tracking, ZERO pitch wobble!) ===
        for (int k = 0; k < 16; k++) {
            float a = (float) k * (6.2831853f / 16.0f) + 0.14f * sinf((float) k * 2.5f);
            float dist = 34000.0f + 8500.0f * (float) (k % 3);
            float sXZ  = 12400.0f + 4000.0f * (float) (k % 2);
            float sY   = 7600.0f + 3800.0f * (0.5f + 0.5f * sinf((float) k * 2.9f));
            vista_push(mountains, &nMtn, camX + cosf(a) * dist, camY - 2400.0f, camZ + sinf(a) * dist, sXZ, sY, a + 0.5f * k, 0.0f, 0.0f,
                       0.34f, 0.44f, 0.58f, 0, 0.30f, 0.36f, 0.48f, 2.0f);
        }
        for (int k = 0; k < 8; k++) {
            float a = (float) k * (6.2831853f / 8.0f) + 0.35f;
            float dist = 21500.0f + 3000.0f * (float) (k & 1);
            vista_push(foothills, &nFoot, camX + cosf(a) * dist, camY - 1700.0f, camZ + sinf(a) * dist, 7800.0f, 3000.0f, a, 0.0f, 0.0f,
                       0.72f, 0.80f, 0.88f, 7, 0.38f, 0.44f, 0.56f, 2.0f);
            if (k % 2 == 0) {
                float wx, wy, wz;
                foothill_point_world(&foothills[nFoot - 1], 0.0f, 0.0f, &wx, &wy, &wz);
                float sc = 500.0f;
                vista_push(houses, &nHouses, wx, wy - sc * 0.14f, wz, sc, sc, atan2f(camX - wx, camZ - wz), 0.0f, 0.0f,
                           0.24f, 0.46f, 0.76f, 1, 0.96f, 0.96f, 0.98f, (float) k);
            }
        }
    } else if (biome == 5) {
        // === BIOME 5 (SSL): DESERT PYRAMIDS, SANDSTONE RIDGES & OBELISKS (pure camY tracking, ZERO pitch wobble!) ===
        for (int k = 0; k < 14; k++) {
            float a = (float) k * (6.2831853f / 14.0f) + 0.1f;
            float dist = 36000.0f + 6500.0f * (float) (k & 1);
            vista_push(mountains, &nMtn, camX + cosf(a) * dist, camY - 900.0f, camZ + sinf(a) * dist,
                       11500.0f, 3800.0f + 1800.0f * (float) (k % 2), a, 0.0f, 0.0f,
                       0.76f, 0.58f, 0.34f, 0, 0.62f, 0.44f, 0.25f, 0.0f);
        }
        for (int k = 0; k < 9; k++) {
            float a = (float) k * (6.2831853f / 9.0f) + 0.25f;
            float dist = 21500.0f + 6400.0f * (float) (k % 3);
            float sXZ  = 3400.0f + 1900.0f * (float) (k % 2);
            float sY   = 3200.0f + 2200.0f * (0.5f + 0.5f * cosf((float) k * 2.1f));
            vista_push(pyramids, &nPyramids, camX + cosf(a) * dist, camY - 550.0f, camZ + sinf(a) * dist, sXZ, sY, a + 0.785f, 0.0f, 0.0f,
                       0.80f, 0.62f, 0.36f, 4, 0.96f, 0.80f, 0.30f, 0.0f);
        }
        for (int k = 0; k < 5; k++) {
            float a = (float) k * (6.2831853f / 5.0f) + 0.65f;
            float dist = 19500.0f + 2600.0f * (float) (k & 1);
            vista_push(pyramids, &nPyramids, camX + cosf(a) * dist, camY - 450.0f, camZ + sinf(a) * dist,
                       640.0f, 3800.0f + 800.0f * (float) (k % 2), a, 0.0f, 0.0f,
                       0.74f, 0.56f, 0.33f, 4, 0.96f, 0.82f, 0.32f, 0.0f);
        }
    }

    // Pass 1: Real 3D Ocean + Sculpted 3D distant terrain, villages, floating islands & interconnected landmarks
    submit_vista_opaque(VISTA_MESH_SEA, seaDisk, nSea, u);
    const uint64_t terrainState = (u[6][1] > -5.0f)
        ? (BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_CULL_CW | BGFX_STATE_BLEND_ALPHA | BGFX_STATE_MSAA)
        : (BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_CULL_CW | BGFX_STATE_MSAA);
    submit_vista_mesh_state(VISTA_MESH_MOUNTAIN,    mountains,   nMtn,      u, terrainState);
    submit_vista_mesh_state(VISTA_MESH_FOOTHILL,    foothills,   nFoot,     u, terrainState);
    submit_vista_opaque(VISTA_MESH_SPIRAL_PEAK, spiralPeaks, nSpiral,   u);
    submit_vista_opaque(VISTA_MESH_TOAD_HOUSE,  houses,      nHouses,   u);
    submit_vista_opaque(VISTA_MESH_TOWER,       towers,      nTowers,   u);
    submit_vista_opaque(VISTA_MESH_CASTLE,      castles,     nCastle,   u);
    submit_vista_opaque(VISTA_MESH_ISLAND,      islands,     nIslands,  u);
    submit_vista_opaque(VISTA_MESH_FORTRESS,    fortresses,  nFort,     u);
    submit_vista_mesh_state(VISTA_MESH_PYRAMID,     pyramids,    nPyramids, u, terrainState);
    submit_vista_opaque(VISTA_MESH_BALLOON,     balloons,    nBalloons, u);
    submit_vista_opaque(VISTA_MESH_AIRSHIP,     ships,       nShips,    u);

    // Pass 2: True alpha-blended translucent parabolic waterfalls & billowing mist plumes!
    submit_vista_translucent(VISTA_MESH_WATERFALL, waterfalls, nFalls, u);

    // Clear ONLY depth so the playable SM64 level renders cleanly in front of the 3D World Beyond!
    next_view(sScene.scene.buffer, 0, 0, sSceneWidth, sSceneHeight, BGFX_CLEAR_DEPTH, 0);
    bgfx_touch(sView);
    sViewportChanged = true;
}

// Evaluates a smooth organic 3D flight trajectory (elliptical soaring + figure-8 weave + thermal undulations)
static void wildlife_eval_path(float t, float cx, float cy, float cz, float rx, float rz,
                               float speed, float phase, float weave, float yAmp, float *ox, float *oy, float *oz) {
    float a = t * speed + phase;
    float w = sinf(a * 2.0f + phase * 0.7f) * weave;
    *ox = cx + cosf(a) * rx + sinf(a * 0.5f + phase) * w * 0.45f;
    *oz = cz + sinf(a) * rz + cosf(a * 1.5f - phase * 0.5f) * w;
    *oy = cy + sinf(a * 1.3f + phase * 1.1f) * yAmp + cosf(a * 2.7f + phase) * (yAmp * 0.30f);
}

// Pushes a single animated 3D bird or bat with exact tangent heading & aerodynamic turn banking!
static void wildlife_push_flyer(struct VistaInstance *list, int *count, int kind,
                                float t, float cx, float cy, float cz, float rx, float rz,
                                float speed, float phase, float weave, float yAmp,
                                float scale, float flapFreq, float glideRatio,
                                float pr, float pg, float pb, float ar, float ag, float ab) {
    const float dt = 0.08f;
    float x0, y0, z0, xm, ym, zm, xp, yp, zp;
    wildlife_eval_path(t,      cx, cy, cz, rx, rz, speed, phase, weave, yAmp, &x0, &y0, &z0);
    wildlife_eval_path(t - dt, cx, cy, cz, rx, rz, speed, phase, weave, yAmp, &xm, &ym, &zm);
    wildlife_eval_path(t + dt, cx, cy, cz, rx, rz, speed, phase, weave, yAmp, &xp, &yp, &zp);
    (void) ym;
    (void) yp;

    float vx = (xp - xm) / (2.0f * dt);
    float vz = (zp - zm) / (2.0f * dt);
    float ax = (xp - 2.0f * x0 + xm) / (dt * dt);
    float az = (zp - 2.0f * z0 + zm) / (dt * dt);
    float spd = sqrtf(vx * vx + vz * vz);
    float yaw = (spd > 1e-3f) ? atan2f(vx, vz) : 0.0f;

    // Aerodynamic banking: inner wing dips cleanly toward the center of every turn!
    float aLeft = (spd > 1e-3f) ? ((ax * vz - az * vx) / spd) : 0.0f;
    float bankGain = (kind == 13) ? 0.00055f : 0.00075f;
    float bank = fminf(fmaxf(-aLeft * bankGain, -0.58f), 0.58f);

    vista_push(list, count, x0, y0, z0, scale, flapFreq, yaw, bank, phase * 3.17f,
               pr, pg, pb, kind, ar, ag, ab, glideRatio);
}

// Pushes a cohesive V-formation flock of 3D birds led by a single soaring flight path
static void wildlife_push_vflock(struct VistaInstance *list, int *count, int nBirds,
                                 float t, float cx, float cy, float cz, float rx, float rz,
                                 float speed, float phase, float weave, float yAmp,
                                 float scale, float flapFreq, float glideRatio, float spacing,
                                 float pr, float pg, float pb, float ar, float ag, float ab) {
    const float dt = 0.08f;
    float lx, ly, lz, xm, ym, zm, xp, yp, zp;
    wildlife_eval_path(t,      cx, cy, cz, rx, rz, speed, phase, weave, yAmp, &lx, &ly, &lz);
    wildlife_eval_path(t - dt, cx, cy, cz, rx, rz, speed, phase, weave, yAmp, &xm, &ym, &zm);
    wildlife_eval_path(t + dt, cx, cy, cz, rx, rz, speed, phase, weave, yAmp, &xp, &yp, &zp);
    (void) ym;
    (void) yp;

    float vx = (xp - xm) / (2.0f * dt);
    float vz = (zp - zm) / (2.0f * dt);
    float ax = (xp - 2.0f * lx + xm) / (dt * dt);
    float az = (zp - 2.0f * lz + zm) / (dt * dt);
    float spd = sqrtf(vx * vx + vz * vz);
    float fx = (spd > 1e-3f) ? (vx / spd) : 0.0f;
    float fz = (spd > 1e-3f) ? (vz / spd) : 1.0f;
    float rxv = fz, rzv = -fx; // perpendicular lateral vector
    float yaw = atan2f(fx, fz);
    float aLeft = (spd > 1e-3f) ? ((ax * vz - az * vx) / spd) : 0.0f;
    float bank = fminf(fmaxf(-aLeft * 0.00075f, -0.52f), 0.52f);

    for (int k = 0; k < nBirds; k++) {
        int rank = (k + 1) / 2;
        float side = (k == 0) ? 0.0f : ((k & 1) ? 1.0f : -1.0f);
        float back = (float) rank * spacing * 1.12f;
        float lat  = side * (float) rank * spacing * 0.92f;
        // Subtle organic individual drift so the V-flock breathes naturally rather than staying rigidly locked!
        float driftB = 22.0f * sinf(t * 0.85f + (float) k * 2.1f);
        float driftL = 18.0f * cosf(t * 0.72f + (float) k * 1.7f);
        float driftY = 18.0f * sinf(t * 1.05f + (float) k * 2.5f) - (float) rank * 14.0f;
        float bx = lx - fx * (back + driftB) + rxv * (lat + driftL);
        float bz = lz - fz * (back + driftB) + rzv * (lat + driftL);
        float by = ly + driftY;
        float sc = scale * (0.94f + 0.06f * cosf((float) k * 1.9f));
        float fq = flapFreq * (0.94f + 0.07f * sinf((float) k * 2.3f));
        vista_push(list, count, bx, by, bz, sc, fq, yaw, bank, phase * 3.17f + (float) k * 1.35f,
                   pr, pg, pb, 12, ar, ag, ab, glideRatio);
    }
}

// Draws living 3D animated bird flocks (daytime/sunset), nocturnal bats (night & BBH/Courtyard),
// AND interactive perched/ground birds & bats on Castle facades, trees & lawns that burst into
// flight when Mario approaches and gracefully return once he moves away!

#define MAX_WILDLIFE_PERCHES 96

enum PerchState { PERCH_IDLE = 0, PERCH_FLEEING, PERCH_RETURNING };

struct WildlifePerch {
    float home[3];
    float homeYaw;
    float pos[3];
    float vel[3];
    float yaw, bank;
    float perchAmt;      // 1.0 = wings folded on perch, 0.0 = full flapping flight
    float stateTimer;
    float fleeDuration;
    float scareDelay;    // Chain-reaction flock ripple delay (>0 = about to take off!)
    float hopTimer;
    float hopStart[3], hopEnd[3];
    float phase;
    float fleeTurn;      // Curving escape arc sign/rate
    float scale;
    float colorP[3], colorA[3];
    int state;
    int spotKind;        // 0 = Castle facade ledge, 1 = Tree crown, 2 = Ground grass/pecking
    bool isBat;
    bool hasGround;      // Ground perches wait for exact cell height snap so nothing ever floats!
    bool active;
};

static struct {
    struct WildlifePerch list[MAX_WILDLIFE_PERCHES];
    int count;
    int lastLvl;
    int treeBirdCount;
    int treeBatCount;
    int groundBirdCount;
    float levelTime;
    float lastTime;
} sPerches;

static uint32_t wildlife_hash(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

static float wildlife_rand01(uint32_t *seed) {
    *seed = wildlife_hash(*seed + 0x9e3779b9u);
    return (float) (*seed & 0xFFFFFFu) / 16777216.0f;
}

// Queries exact dry flat ground height from the live particle height grid around the camera
static bool wildlife_ground_y(const struct SceneEffects *scene, float x, float z, float *outY) {
    const struct SceneParticles *air = &scene->particles;
    int cx = (int) floorf(x / PARTICLE_CELL_SIZE);
    int cz = (int) floorf(z / PARTICLE_CELL_SIZE);
    if (cx < air->first_cell[0] || cz < air->first_cell[1]
        || cx >= air->first_cell[0] + PARTICLE_CELLS || cz >= air->first_cell[1] + PARTICLE_CELLS) {
        return false;
    }
    const struct ParticleCell *cell = &air->cells[cz & (PARTICLE_CELLS - 1)][cx & (PARTICLE_CELLS - 1)];
    if (cell->water > 0.0f || cell->height < -19000.0f || fabsf(cell->slope[0]) + fabsf(cell->slope[1]) > 0.55f) {
        return false;
    }
    *outY = cell->height;
    return true;
}

static void wildlife_add_perch(float x, float y, float z, float yaw, float scale, int spotKind, bool isBat, bool hasGround,
                               float pr, float pg, float pb, float ar, float ag, float ab, uint32_t seed) {
    if (sPerches.count >= MAX_WILDLIFE_PERCHES) {
        return;
    }
    struct WildlifePerch *p = &sPerches.list[sPerches.count++];
    memset(p, 0, sizeof(*p));
    p->home[0] = p->pos[0] = x;
    p->home[1] = p->pos[1] = y;
    p->home[2] = p->pos[2] = z;
    p->homeYaw = p->yaw = yaw;
    p->perchAmt = 1.0f;
    p->fleeDuration = 5.4f + 2.2f * wildlife_rand01(&seed);
    p->hopTimer = 0.45f + 1.25f * wildlife_rand01(&seed);
    p->phase = wildlife_rand01(&seed) * 6.2831853f;
    p->fleeTurn = (wildlife_rand01(&seed) > 0.5f ? 1.0f : -1.0f) * (0.35f + 0.35f * wildlife_rand01(&seed));
    p->scale = scale;
    p->colorP[0] = pr; p->colorP[1] = pg; p->colorP[2] = pb;
    p->colorA[0] = ar; p->colorA[1] = ag; p->colorA[2] = ab;
    p->state = PERCH_IDLE;
    p->spotKind = spotKind;
    p->isBat = isBat;
    p->hasGround = hasGround;
    p->active = true;
}

// Vibrant Mushroom-Kingdom bird palettes (Odyssey-inspired: Castle white dove, sky blue, canary yellow, cardinal red, mint teal!)
static void wildlife_biome_palette(int lvl, int idx, float pr[3], float ac[3]) {
    static const float marioP[5][3] = {
        { 0.96f, 0.96f, 0.95f }, // Snowy Castle Dove
        { 0.18f, 0.58f, 0.96f }, // Sky Bluebird
        { 0.98f, 0.80f, 0.14f }, // Sunny Canary Yellow
        { 0.92f, 0.24f, 0.22f }, // Cheerful Cardinal Red
        { 0.20f, 0.78f, 0.58f }, // Lush Emerald-Teal Songbird
    };
    static const float marioA[5][3] = {
        { 0.40f, 0.48f, 0.62f },
        { 0.08f, 0.24f, 0.56f },
        { 0.78f, 0.42f, 0.08f },
        { 0.48f, 0.10f, 0.12f },
        { 0.09f, 0.36f, 0.28f },
    };
    if (lvl == 4 || lvl == 5 || lvl == 12) {
        // Coastal Seagulls (crisp snowy white + slate-charcoal wingtips)
        pr[0] = 0.96f; pr[1] = 0.97f; pr[2] = 0.98f;
        ac[0] = 0.18f; ac[1] = 0.22f; ac[2] = 0.28f;
    } else if (lvl == 6 || lvl == 7) {
        // Cozy Winter Snow-Birds (snowy white, ice blue & cardinal red!)
        int k = idx % 3;
        if (k == 0) {
            pr[0] = 0.95f; pr[1] = 0.97f; pr[2] = 1.00f; ac[0] = 0.42f; ac[1] = 0.56f; ac[2] = 0.76f;
        } else if (k == 1) {
            pr[0] = 0.34f; pr[1] = 0.68f; pr[2] = 0.96f; ac[0] = 0.14f; ac[1] = 0.34f; ac[2] = 0.62f;
        } else {
            pr[0] = 0.90f; pr[1] = 0.24f; pr[2] = 0.22f; ac[0] = 0.46f; ac[1] = 0.10f; ac[2] = 0.12f;
        }
    } else if (lvl == 9) {
        // Warm Desert & Oasis Birds (sandy gold, turquoise & terracotta)
        int k = idx % 3;
        if (k == 0) {
            pr[0] = 0.94f; pr[1] = 0.72f; pr[2] = 0.26f; ac[0] = 0.48f; ac[1] = 0.28f; ac[2] = 0.10f;
        } else if (k == 1) {
            pr[0] = 0.20f; pr[1] = 0.74f; pr[2] = 0.78f; ac[0] = 0.08f; ac[1] = 0.34f; ac[2] = 0.42f;
        } else {
            pr[0] = 0.86f; pr[1] = 0.42f; pr[2] = 0.20f; ac[0] = 0.42f; ac[1] = 0.16f; ac[2] = 0.08f;
        }
    } else {
        int ci = idx % 5;
        pr[0] = marioP[ci][0]; pr[1] = marioP[ci][1]; pr[2] = marioP[ci][2];
        ac[0] = marioA[ci][0]; ac[1] = marioA[ci][1]; ac[2] = marioA[ci][2];
    }
}

static void wildlife_init_level_perches(const struct SceneEffects *scene, int lvl) {
    sPerches.count = 0;
    sPerches.lastLvl = lvl;
    sPerches.treeBirdCount = 0;
    sPerches.treeBatCount = 0;
    sPerches.groundBirdCount = 0;
    sPerches.levelTime = 0.0f;

    if (lvl == 1) {
        // === CASTLE GROUNDS: LARGER MARIO-STYLE BIRDS ON FACADE, PILLARS, BRIDGE, COURTYARD & GARDENS! ===
        // 1. Stone Bridge Entrance Pillars, Castle Front Balcony & Upper Cornice (6 iconic perched Castle doves!)
        static const float castleFacade[6][4] = {
            // x, y, z, outward yaw
            {  -500.0f,  964.0f,  -262.0f,  0.35f }, // Left bridge entrance stone pillar
            {   502.0f,  964.0f,  -258.0f, -0.35f }, // Right bridge entrance stone pillar
            {  -520.0f, 1692.0f, -2135.0f,  0.15f }, // Castle front balcony ledge (left)
            {   520.0f, 1692.0f, -2135.0f, -0.15f }, // Castle front balcony ledge (right)
            { -1850.0f, 2339.0f, -2600.0f,  0.22f }, // Upper front left cornice
            {  1850.0f, 2339.0f, -2600.0f, -0.22f }, // Upper front right cornice
        };
        for (int k = 0; k < 6; k++) {
            uint32_t sd = 1001u + (uint32_t) k * 37u;
            float pr[3], ac[3];
            wildlife_biome_palette(1, (k < 4) ? 0 : (k % 5), pr, ac);
            wildlife_add_perch(castleFacade[k][0], castleFacade[k][1], castleFacade[k][2], castleFacade[k][3],
                               45.0f, 0, false, true,
                               pr[0], pr[1], pr[2], ac[0], ac[1], ac[2], sd);
        }

        // 2. 16 Lively Mario-Style Ground Birds hopping, strolling & pecking across the paths, bridge, courtyard & gardens!
        static const float castleGround[16][4] = {
            // x, fallbackY, z, exactHardcoded (1=exact stone/path Y, 0=live ground snap for grassy gardens!)
            {  -820.0f, 260.0f,  3920.0f, 1.0f }, // Starting dirt path ahead of Mario (always visible right away!)
            {  -690.0f, 260.0f,  3840.0f, 1.0f }, // Starting dirt path pair
            { -1620.0f, 260.0f,  4080.0f, 0.0f }, // Starting left lawn
            {  -420.0f, 482.0f,  3080.0f, 1.0f }, // Path climbing toward bridge
            {  -145.0f, 803.0f,  1120.0f, 1.0f }, // Strolling on the stone bridge deck (left)
            {   135.0f, 795.0f,  1480.0f, 1.0f }, // Strolling on the stone bridge deck (right)
            {  -240.0f, 906.0f, -1120.0f, 1.0f }, // Open stone courtyard in front of Castle
            {   195.0f, 906.0f, -1260.0f, 1.0f }, // Open stone courtyard pair
            {    20.0f, 892.0f, -1580.0f, 1.0f }, // Near Castle front entrance steps
            // Vibrant Castle gardens & flower meadows (tall enough at scale 40..44 to stand proudly above grass!)
            { -1120.0f, 260.0f,  2850.0f, 0.0f }, // Left front meadow
            { -2050.0f, 260.0f,  2100.0f, 0.0f }, // Left flower garden
            { -1020.0f, 260.0f,  1260.0f, 0.0f }, // Left moatside lawn
            {   320.0f, 260.0f,  2020.0f, 0.0f }, // Right flower garden
            {  1480.0f, 260.0f,  1660.0f, 0.0f }, // East lawn
            { -4850.0f, 260.0f,  1380.0f, 0.0f }, // West garden near waterfall path
            {  5900.0f, 260.0f, -2050.0f, 0.0f }, // East Castle garden
        };
        for (int k = 0; k < 16; k++) {
            uint32_t sd = 2001u + (uint32_t) k * 53u;
            float pr[3], ac[3];
            // Courtyard & bridge birds favor iconic snowy doves & sky-blue birds; gardens have full rainbow variety!
            int ci = (k >= 4 && k <= 8) ? (k % 2) : (k % 5);
            wildlife_biome_palette(1, ci, pr, ac);
            float gy = castleGround[k][1];
            bool exact = (castleGround[k][3] > 0.5f);
            bool ok = exact;
            if (!exact) {
                ok = wildlife_ground_y(scene, castleGround[k][0], castleGround[k][2], &gy);
            }
            wildlife_add_perch(castleGround[k][0], ok ? gy : castleGround[k][1], castleGround[k][2],
                               wildlife_rand01(&sd) * 6.283f, 40.0f + 4.0f * (float) (k % 2),
                               2, false, ok,
                               pr[0], pr[1], pr[2], ac[0], ac[1], ac[2], sd);
            sPerches.groundBirdCount++;
        }
    }
}

// Automatically populates lively walking/hopping ground birds in ALL other outdoor bird-friendly levels
// (BOB, WF, TTM, THI, JRB, CCM, SL, SSL) using live flat-ground cells — ZERO pop-in near Mario!
static void wildlife_discover_ground_birds(const struct SceneEffects *scene, int lvl) {
    if (lvl == 1 || lvl == 10 || lvl == 11 || lvl == 8) {
        return; // Castle uses curated spots; BBH/Courtyard are nocturnal bats; RR/TOTWC are sky-only
    }
    const int targetGround = (lvl == 2) ? 12 : (lvl == 3 || lvl == 4 || lvl == 5 || lvl == 12) ? 9 : 7;
    if (sPerches.groundBirdCount >= targetGround) {
        return;
    }

    const float px = scene->player[0];
    const float pz = scene->player[2];
    const bool initialLoad = (sPerches.levelTime < 1.2f);
    // On level start, populate right into visible lawns (420..1550u); later only discover farther out (1100..1650u) so nothing pops!
    const float minR = initialLoad ? 420.0f : 1100.0f;
    const float maxR = 1650.0f;

    uint32_t sd = (uint32_t) (lvl * 977) ^ ((uint32_t) sPerches.groundBirdCount * 2654435761u) ^ (uint32_t) (sPerches.levelTime * 60.0f);
    for (int tries = 0; tries < 24 && sPerches.groundBirdCount < targetGround && sPerches.count < MAX_WILDLIFE_PERCHES; tries++) {
        float ang = wildlife_rand01(&sd) * 6.2831853f;
        float rad = minR + (maxR - minR) * wildlife_rand01(&sd);
        float gx = px + cosf(ang) * rad;
        float gz = pz + sinf(ang) * rad;
        float gy = 0.0f;
        if (!wildlife_ground_y(scene, gx, gz, &gy)) {
            continue;
        }
        // Keep vertical elevation reasonable near Mario so birds aren't hidden on distant subterranean ledges
        if (fabsf(gy - scene->player[1]) > 750.0f) {
            continue;
        }
        // Keep ground clusters nicely spaced (>= 520u apart, allowing cozy pairs!)
        bool tooClose = false;
        for (int p = 0; p < sPerches.count; p++) {
            if (sPerches.list[p].spotKind != 2) continue;
            float dx = gx - sPerches.list[p].home[0];
            float dz = gz - sPerches.list[p].home[2];
            if (dx * dx + dz * dz < 520.0f * 520.0f) {
                tooClose = true;
                break;
            }
        }
        if (tooClose) {
            continue;
        }
        float pr[3], ac[3];
        wildlife_biome_palette(lvl, sPerches.groundBirdCount, pr, ac);
        float sc = (lvl == 4 || lvl == 5 || lvl == 12) ? 45.0f : 41.0f;
        wildlife_add_perch(gx, gy, gz, wildlife_rand01(&sd) * 6.283f, sc, 2, false, true,
                           pr[0], pr[1], pr[2], ac[0], ac[1], ac[2], sd);
        sPerches.groundBirdCount++;

        // 50% chance to spawn a friendly buddy bird 115 units beside it so they hop & flee as a cute pair!
        if (sPerches.groundBirdCount < targetGround && sPerches.count < MAX_WILDLIFE_PERCHES && (sPerches.groundBirdCount & 1) == 1) {
            float bang = wildlife_rand01(&sd) * 6.2831853f;
            float bx = gx + cosf(bang) * 115.0f;
            float bz = gz + sinf(bang) * 115.0f;
            float by = gy;
            if (wildlife_ground_y(scene, bx, bz, &by) && fabsf(by - gy) < 40.0f) {
                wildlife_biome_palette(lvl, sPerches.groundBirdCount, pr, ac);
                wildlife_add_perch(bx, by, bz, wildlife_rand01(&sd) * 6.283f, sc * 0.96f, 2, false, true,
                                   pr[0], pr[1], pr[2], ac[0], ac[1], ac[2], sd ^ 0x3C3Cu);
                sPerches.groundBirdCount++;
            }
        }
    }
}

// Incrementally registers tree-top birds & nocturnal tree bats WITHOUT EVER wiping active perches!
static void wildlife_register_trees(const struct SceneEffects *scene, int lvl) {
    const bool isHaunted = (lvl == 10 || lvl == 11);
    const bool isSnow    = (lvl == 6 || lvl == 7);

    const int maxTreeBirds = isHaunted ? 0 : (lvl == 1 ? 6 : 4);
    const int maxTreeBats  = isSnow ? 0 : (isHaunted ? 6 : 3);
    if (sPerches.treeBirdCount >= maxTreeBirds && sPerches.treeBatCount >= maxTreeBats) {
        return;
    }

    for (int i = 0; i < scene->num_trees && sPerches.count < MAX_WILDLIFE_PERCHES; i++) {
        if (sPerches.treeBirdCount >= maxTreeBirds && sPerches.treeBatCount >= maxTreeBats) {
            break;
        }
        const struct SceneTree *tr = &scene->trees[i];
        if (tr->kind == TREE_KIND_NONE || tr->scale < 0.45f) {
            continue;
        }
        if (sPerches.levelTime > 1.2f) {
            float cdx = tr->position[0] - scene->camera[0];
            float cdz = tr->position[2] - scene->camera[2];
            if (cdx * cdx + cdz * cdz < 1500.0f * 1500.0f) {
                continue;
            }
        }
        bool tooClose = false;
        for (int p = 0; p < sPerches.count; p++) {
            if (sPerches.list[p].spotKind != 1) continue;
            float dx = tr->position[0] - sPerches.list[p].home[0];
            float dz = tr->position[2] - sPerches.list[p].home[2];
            if (dx * dx + dz * dz < 980.0f * 980.0f) {
                tooClose = true;
                break;
            }
        }
        if (tooClose) {
            continue;
        }
        uint32_t sd = (uint32_t) lroundf(tr->position[0]) * 73856093u ^ (uint32_t) lroundf(tr->position[2]) * 19349663u;
        float ang = wildlife_rand01(&sd) * 6.2831853f;
        float offR = (tr->kind == TREE_KIND_BROADLEAF) ? (75.0f * tr->scale)
                   : (tr->kind == TREE_KIND_PALM)      ? (52.0f * tr->scale)
                                                       : (16.0f * tr->scale);
        float topY = (tr->kind == TREE_KIND_BROADLEAF) ? (528.0f * tr->scale)
                   : (tr->kind == TREE_KIND_PALM)      ? (468.0f * tr->scale)
                                                       : (518.0f * tr->scale);

        if (sPerches.treeBirdCount < maxTreeBirds) {
            float pr[3], ac[3];
            wildlife_biome_palette(lvl, sPerches.treeBirdCount, pr, ac);
            wildlife_add_perch(tr->position[0] + cosf(ang) * offR, tr->position[1] + topY,
                               tr->position[2] + sinf(ang) * offR, ang, 43.0f, 1, false, true,
                               pr[0], pr[1], pr[2], ac[0], ac[1], ac[2], sd);
            sPerches.treeBirdCount++;
        } else if (sPerches.treeBatCount < maxTreeBats) {
            float batR = (tr->kind == TREE_KIND_BROADLEAF) ? (116.0f * tr->scale) : (62.0f * tr->scale);
            float batY = (tr->kind == TREE_KIND_BROADLEAF) ? (335.0f * tr->scale) : (310.0f * tr->scale);
            wildlife_add_perch(tr->position[0] + cosf(ang) * batR, tr->position[1] + batY,
                               tr->position[2] + sinf(ang) * batR, ang,
                               36.0f, 1, true, true,
                               0.11f, 0.10f, 0.14f, 0.17f, 0.13f, 0.21f, sd ^ 0x55AAu);
            sPerches.treeBatCount++;
        }
    }
}

static void wildlife_trigger_flee(struct WildlifePerch *p, const float player[3]) {
    if (p->state != PERCH_IDLE) {
        return;
    }
    p->state = PERCH_FLEEING;
    p->stateTimer = 0.0f;
    p->scareDelay = 0.0f;
    float dx = p->pos[0] - player[0];
    float dz = p->pos[2] - player[2];
    float len = sqrtf(dx * dx + dz * dz);
    float awayAng = (len > 10.0f) ? atan2f(dx, dz) : p->homeYaw;
    awayAng += p->fleeTurn * 0.55f;
    float initSpd = p->isBat ? 360.0f : 310.0f;
    p->vel[0] = sinf(awayAng) * initSpd;
    p->vel[1] = p->isBat ? 185.0f : 235.0f;
    p->vel[2] = cosf(awayAng) * initSpd;
    p->yaw = awayAng;
}

static void draw_wildlife(void) {
    const struct SceneEffects *scene = &gSceneEffects;
    const struct SceneDay *day = &scene->day;
    if (!sVista.ready || !scene->valid || scene->underwater || !scene->open_sky) {
        return;
    }
    if (!configTrees && !configHaze && !configClouds && configParticles == 0) {
        return;
    }

    const int lvl = scene->vista_level;
    if (lvl <= 0) {
        return; // Keep lava, Bowser, indoor & underground levels clean
    }

    const float t = scene->particles.time;
    float dt = t - sPerches.lastTime;
    if (dt < 0.0f || dt > 0.12f) {
        dt = 0.016f;
    }
    sPerches.lastTime = t;

    if (sPerches.lastLvl != lvl) {
        wildlife_init_level_perches(scene, lvl);
    }
    sPerches.levelTime += dt;
    wildlife_discover_ground_birds(scene, lvl);
    if (scene->num_trees > 0) {
        wildlife_register_trees(scene, lvl);
    }

    const bool isHaunted = (lvl == 10 || lvl == 11); // BBH & Castle Courtyard
    const bool isSnowLvl = (lvl == 6 || lvl == 7);   // CCM & SL
    const float night = isHaunted ? 1.0f : (day->active ? day->night : 0.0f);
    const float storm = configClouds ? fminf(fmaxf(scene->clouds, 0.0f), 1.0f) : 0.0f;
    const float wetness = fminf(fmaxf(scene->wetness, 0.0f), 1.0f);
    const float snows = scene->snow > 0.0f ? 1.0f : 0.0f;
    const float warm = day->active ? (day->own_haze * (1.0f - night)) : 0.0f;
    const float camX = scene->camera[0];
    const float camY = scene->camera[1];
    const float camZ = scene->camera[2];

    // Smooth weather & day/night reactivity (birds shelter during storms, snow & night; bats emerge at night!)
    float badWeather = storm * 1.05f + wetness * 0.85f + snows * 1.15f;
    if (lvl == 12) {
        badWeather = fmaxf(0.0f, badWeather - 0.35f);
    }
    float weatherHide = fminf(fmaxf((badWeather - 0.16f) / 0.36f, 0.0f), 1.0f);
    float nightHide = fminf(fmaxf((night - 0.06f) / 0.34f, 0.0f), 1.0f);
    float birdVis = isHaunted ? 0.0f : (1.0f - weatherHide) * (1.0f - nightHide);
    birdVis = birdVis * birdVis * (3.0f - 2.0f * birdVis);

    float batWeatherHide = fminf(fmaxf((wetness - (isHaunted ? 0.50f : 0.32f)) / 0.32f, 0.0f), 1.0f);
    float batNightShow = isHaunted ? 1.0f : fminf(fmaxf((night - 0.18f) / 0.34f, 0.0f), 1.0f);
    float batVis = (isSnowLvl || snows > 0.45f) ? 0.0f : batNightShow * (1.0f - batWeatherHide);
    batVis = batVis * batVis * (3.0f - 2.0f * batVis);

    float u[8][4] = { { 0 } };
    u[0][3] = night;
    u[1][3] = storm;
    u[2][3] = warm;
    u[3][3] = snows;
    u[4][3] = day->active ? day->bright : 1.0f;
    u[5][0] = wetness;
    u[5][1] = fminf(fmaxf(scene->cloud_cover, 0.0f), 1.0f);
    u[5][2] = t;
    u[5][3] = (float) scene->vista_biome;

    struct VistaInstance birds[128], bats[64];
    int nBirds = 0, nBats = 0;

    // === PART A: INTERACTIVE PERCHED & GROUND BIRDS + TREE BATS ===
    // React to Mario's proximity with chain-reaction flock startles, sweeping escape arcs & graceful returns!
    for (int i = 0; i < sPerches.count; i++) {
        struct WildlifePerch *p = &sPerches.list[i];
        if (!p->active) {
            continue;
        }
        const float vis = p->isBat ? batVis : birdVis;

        // Live ground-height snap ONLY for BOB ground perches that didn't have exact hardcoded collision Y yet!
        if (p->spotKind == 2 && !p->hasGround) {
            float gy = 0.0f;
            if (wildlife_ground_y(scene, p->home[0], p->home[2], &gy)) {
                p->home[1] = gy;
                p->pos[1] = gy;
                p->hasGround = true;
            }
            if (!p->hasGround) {
                continue;
            }
        }

        // If weather/time hides this species and it's idle, startle it away or skip if already gone
        if (vis <= 0.02f) {
            if (p->state == PERCH_IDLE) {
                continue;
            }
        }

        float mdx = p->pos[0] - scene->player[0];
        float mdy = p->pos[1] - (scene->player[1] + 80.0f);
        float mdz = p->pos[2] - scene->player[2];
        float mDistXZ = sqrtf(mdx * mdx + mdz * mdz);
        float mDist3D = sqrtf(mdx * mdx + mdy * mdy + mdz * mdz);

        if (p->state == PERCH_IDLE) {
            p->perchAmt = fminf(1.0f, p->perchAmt + dt * 3.5f);
            p->bank *= fmaxf(0.0f, 1.0f - dt * 6.0f);

            // Check Mario startle proximity OR chain-reaction flock ripple OR incoming rain/night!
            bool startled = false;
            if (vis < 0.25f) {
                startled = true;
            } else if (p->spotKind == 2 && mDist3D < 440.0f) {
                startled = true;
            } else if (p->spotKind == 0 && mDist3D < 480.0f) {
                startled = true;
            } else if (p->spotKind == 1 && mDistXZ < 360.0f && fabsf(mdy) < 720.0f) {
                startled = true;
            }

            if (p->scareDelay > 0.0f) {
                p->scareDelay -= dt;
                if (p->scareDelay <= 0.0f) {
                    startled = true;
                }
            }

            if (startled) {
                wildlife_trigger_flee(p, scene->player);
                // Chain-reaction: startle nearby flockmates within 380 units with a natural 0.08..0.24s ripple!
                for (int j = 0; j < sPerches.count; j++) {
                    if (j == i) continue;
                    struct WildlifePerch *q = &sPerches.list[j];
                    if (!q->active || q->state != PERCH_IDLE || q->isBat != p->isBat || q->scareDelay > 0.0f) {
                        continue;
                    }
                    float nx = q->pos[0] - p->pos[0], ny = q->pos[1] - p->pos[1], nz = q->pos[2] - p->pos[2];
                    if (nx * nx + ny * ny + nz * nz < 380.0f * 380.0f) {
                        q->scareDelay = 0.08f + 0.16f * (float) ((j * 7) % 5) / 4.0f;
                    }
                }
            } else if (p->spotKind == 2) {
                // Lively Mario-style bird hopping & strolling around the garden/path/meadow patch!
                p->hopTimer -= dt;
                if (p->hopTimer <= 0.0f) {
                    if (p->hopTimer > -0.30f) {
                        float uHop = (-p->hopTimer) / 0.30f;
                        p->pos[0] = p->hopStart[0] + (p->hopEnd[0] - p->hopStart[0]) * uHop;
                        p->pos[2] = p->hopStart[2] + (p->hopEnd[2] - p->hopStart[2]) * uHop;
                        float gy = p->home[1];
                        if (wildlife_ground_y(scene, p->pos[0], p->pos[2], &gy) && fabsf(gy - p->home[1]) < 65.0f) {
                            p->pos[1] = gy + sinf(uHop * 3.14159f) * 28.0f;
                        } else {
                            p->pos[1] = p->home[1] + sinf(uHop * 3.14159f) * 28.0f;
                        }
                    } else {
                        // Pick next lively hop target within a 240-unit stroll zone around home (staying on dry flat ground!)
                        uint32_t hsd = (uint32_t) (t * 100.0f) ^ ((uint32_t) i * 2654435761u);
                        // Mix quick playful hops (0.55..1.1s) with brief pecking pauses (1.6..2.4s)
                        p->hopTimer = (wildlife_rand01(&hsd) < 0.65f)
                            ? (0.55f + 0.65f * wildlife_rand01(&hsd))
                            : (1.55f + 1.05f * wildlife_rand01(&hsd));
                        p->hopStart[0] = p->pos[0];
                        p->hopStart[1] = p->pos[1];
                        p->hopStart[2] = p->pos[2];
                        float bestX = p->home[0], bestZ = p->home[2];
                        for (int tries = 0; tries < 4; tries++) {
                            float ang = p->yaw + (wildlife_rand01(&hsd) - 0.5f) * 2.4f;
                            float step = 58.0f + 52.0f * wildlife_rand01(&hsd);
                            float nx = p->pos[0] + sinf(ang) * step;
                            float nz = p->pos[2] + cosf(ang) * step;
                            float hx = nx - p->home[0], hz = nz - p->home[2];
                            if (hx * hx + hz * hz > 240.0f * 240.0f) {
                                // Steer gently back toward home garden/courtyard center
                                float backAng = atan2f(-hx, -hz);
                                nx = p->pos[0] + sinf(backAng) * step;
                                nz = p->pos[2] + cosf(backAng) * step;
                            }
                            float testY = p->home[1];
                            if (wildlife_ground_y(scene, nx, nz, &testY) && fabsf(testY - p->home[1]) < 55.0f) {
                                bestX = nx; bestZ = nz;
                                break;
                            }
                        }
                        p->hopEnd[0] = bestX;
                        p->hopEnd[2] = bestZ;
                        float hdx = p->hopEnd[0] - p->hopStart[0];
                        float hdz = p->hopEnd[2] - p->hopStart[2];
                        if (hdx * hdx + hdz * hdz > 4.0f) {
                            p->yaw = atan2f(hdx, hdz);
                        }
                    }
                } else {
                    float gy = p->home[1];
                    if (wildlife_ground_y(scene, p->pos[0], p->pos[2], &gy) && fabsf(gy - p->home[1]) < 65.0f) {
                        p->pos[1] = gy;
                    } else {
                        p->pos[1] = p->home[1];
                    }
                    p->hopStart[0] = p->pos[0];
                    p->hopStart[1] = p->pos[1];
                    p->hopStart[2] = p->pos[2];
                    float ang = p->yaw;
                    p->hopEnd[0] = p->pos[0] + sinf(ang) * 58.0f;
                    p->hopEnd[2] = p->pos[2] + cosf(ang) * 58.0f;
                }
            }
        } else if (p->state == PERCH_FLEEING) {
            p->stateTimer += dt;
            p->perchAmt = fmaxf(0.0f, p->perchAmt - dt * 4.8f);

            // Sweeping curving climb away from Mario!
            float curAng = atan2f(p->vel[0], p->vel[2]);
            float turnRate = p->fleeTurn * (p->stateTimer > 0.7f ? 0.65f : 0.25f);
            curAng += turnRate * dt;
            float spdXZ = p->isBat ? 420.0f : 385.0f;
            p->vel[0] = sinf(curAng) * spdXZ;
            p->vel[2] = cosf(curAng) * spdXZ;
            float targetVy = (p->stateTimer < 1.8f) ? (p->isBat ? 200.0f : 250.0f) : 95.0f;
            p->vel[1] += (targetVy - p->vel[1]) * fminf(1.0f, dt * 2.5f);

            p->pos[0] += p->vel[0] * dt;
            p->pos[1] += p->vel[1] * dt;
            p->pos[2] += p->vel[2] * dt;
            p->yaw = curAng;
            float targetBank = fminf(fmaxf(-turnRate * 0.95f, -0.52f), 0.52f);
            p->bank += (targetBank - p->bank) * fminf(1.0f, dt * 5.0f);

            float hdx = p->home[0] - scene->player[0];
            float hdz = p->home[2] - scene->player[2];
            float homeMarioDist = sqrtf(hdx * hdx + hdz * hdz);
            if (p->stateTimer > p->fleeDuration && vis > 0.45f && homeMarioDist > 760.0f) {
                p->state = PERCH_RETURNING;
                p->stateTimer = 0.0f;
            }
        } else if (p->state == PERCH_RETURNING) {
            p->stateTimer += dt;
            float tx = p->home[0] - p->pos[0];
            float ty = p->home[1] - p->pos[1];
            float tz = p->home[2] - p->pos[2];
            float distH = sqrtf(tx * tx + tz * tz);
            float dist3 = sqrtf(tx * tx + ty * ty + tz * tz);

            // Re-startle immediately if Mario runs back toward the perch during landing!
            if (mDist3D < 420.0f || vis < 0.25f) {
                p->state = PERCH_IDLE;
                wildlife_trigger_flee(p, scene->player);
            } else if (dist3 < 28.0f || p->stateTimer > 14.0f) {
                p->pos[0] = p->home[0];
                p->pos[1] = p->home[1];
                p->pos[2] = p->home[2];
                p->yaw = p->homeYaw;
                p->bank = 0.0f;
                p->perchAmt = 1.0f;
                p->state = PERCH_IDLE;
                p->stateTimer = 0.0f;
            } else {
                float speed = fminf(360.0f, 110.0f + dist3 * 0.48f);
                float inv = 1.0f / fmaxf(dist3, 1.0f);
                float dvx = tx * inv * speed;
                float dvy = ty * inv * speed + (distH > 220.0f ? 35.0f : 0.0f);
                float dvz = tz * inv * speed;
                p->vel[0] += (dvx - p->vel[0]) * fminf(1.0f, dt * 3.0f);
                p->vel[1] += (dvy - p->vel[1]) * fminf(1.0f, dt * 3.0f);
                p->vel[2] += (dvz - p->vel[2]) * fminf(1.0f, dt * 3.0f);
                p->pos[0] += p->vel[0] * dt;
                p->pos[1] += p->vel[1] * dt;
                p->pos[2] += p->vel[2] * dt;
                float newYaw = atan2f(p->vel[0], p->vel[2]);
                float dyaw = newYaw - p->yaw;
                while (dyaw >  3.14159f) dyaw -= 6.283185f;
                while (dyaw < -3.14159f) dyaw += 6.283185f;
                p->yaw = newYaw;
                float tBank = fminf(fmaxf(-dyaw * 2.2f, -0.45f), 0.45f);
                p->bank += (tBank - p->bank) * fminf(1.0f, dt * 5.0f);
                // Smoothly flare & fold wings in final 110 units before touchdown!
                p->perchAmt = fminf(fmaxf(1.0f - (dist3 - 25.0f) / 95.0f, 0.0f), 1.0f);
            }
        }

        // Fade out gently if fleeing bird climbed far away in bad weather/night
        float fleeFade = 1.0f;
        if (p->state == PERCH_FLEEING && p->stateTimer > p->fleeDuration) {
            fleeFade = fmaxf(0.0f, 1.0f - (p->stateTimer - p->fleeDuration) / 2.2f);
            if (fleeFade <= 0.02f) {
                if (vis <= 0.02f) {
                    // Reset quietly to home once hidden by storm/night so it's ready when clear weather returns!
                    p->pos[0] = p->home[0]; p->pos[1] = p->home[1]; p->pos[2] = p->home[2];
                    p->state = PERCH_IDLE; p->perchAmt = 1.0f; p->stateTimer = 0.0f;
                }
                continue;
            }
        }

        float scOut = p->scale * (0.25f + 0.75f * fminf(vis, fleeFade));
        // Negative glide_ratio signals perched folded wings (-perchAmt); negative flapFreq enables ground pecking!
        float glideParam = (p->perchAmt > 0.02f) ? -p->perchAmt : (p->state == PERCH_FLEEING ? 0.08f : 0.35f);
        float flapFreq = p->isBat ? 13.5f : (p->state == PERCH_FLEEING ? 14.2f : 9.4f);
        if (!p->isBat && p->spotKind == 2 && p->state == PERCH_IDLE) {
            flapFreq = -flapFreq; // Enables cute grass-pecking animation in vs_vista.sc!
        }

        if (p->isBat) {
            if (nBats < 64) {
                vista_push(bats, &nBats, p->pos[0], p->pos[1], p->pos[2], scOut, flapFreq, p->yaw, p->bank, p->phase,
                           p->colorP[0], p->colorP[1], p->colorP[2], 13,
                           p->colorA[0], p->colorA[1], p->colorA[2], glideParam);
            }
        } else {
            if (nBirds < 128) {
                vista_push(birds, &nBirds, p->pos[0], p->pos[1], p->pos[2], scOut, flapFreq, p->yaw, p->bank, p->phase,
                           p->colorP[0], p->colorP[1], p->colorP[2], 12,
                           p->colorA[0], p->colorA[1], p->colorA[2], glideParam);
            }
        }
    }

    // === PART B: DISTANT SOARING SKY BIRD FLOCKS (CLEAN, LARGER & CLEAR FAR OUT OVER HORIZON!) ===
    if (birdVis > 0.02f) {
        const float liftY = (1.0f - birdVis) * 1600.0f;
        const float scVis = 0.25f + 0.75f * birdVis;

        if (lvl == 1) {
            wildlife_push_vflock(birds, &nBirds, 6, t,
                                 0.0f, 3650.0f + liftY, -2800.0f, 6400.0f, 5600.0f,
                                 0.058f, 0.45f, 360.0f, 200.0f,
                                 88.0f * scVis, 6.0f, 0.56f, 390.0f,
                                 0.96f, 0.96f, 0.95f, 0.34f, 0.42f, 0.58f);
        } else if (lvl == 2) {
            wildlife_push_vflock(birds, &nBirds, 5, t,
                                 400.0f, 3900.0f + liftY, 0.0f, 6600.0f, 5800.0f,
                                 0.056f, 0.7f, 400.0f, 220.0f,
                                 90.0f * scVis, 5.8f, 0.58f, 400.0f,
                                 0.96f, 0.96f, 0.95f, 0.34f, 0.42f, 0.58f);
            for (int k = 0; k < 2; k++) {
                wildlife_push_flyer(birds, &nBirds, 12, t,
                                    1800.0f, 4750.0f + 380.0f * (float) k + liftY, -1600.0f,
                                    3800.0f + 600.0f * (float) k, 3400.0f,
                                    0.052f * (k == 0 ? 1.0f : -1.0f), (float) k * 3.1f + 0.5f, 260.0f, 180.0f,
                                    88.0f * scVis, 4.8f, 0.78f,
                                    0.72f, 0.46f, 0.22f, 0.24f, 0.14f, 0.08f);
            }
        } else if (lvl == 4 || lvl == 5 || lvl == 12) {
            float baseH = (lvl == 12) ? 2100.0f : fmaxf(camY + 1150.0f, scene->vista_sea_y + 2400.0f);
            wildlife_push_vflock(birds, &nBirds, 5, t,
                                 camX * 0.35f, baseH + 550.0f + liftY, camZ * 0.35f,
                                 5800.0f, 5200.0f, 0.060f, 0.6f, 420.0f, 240.0f,
                                 92.0f * scVis, 5.4f, 0.68f, 430.0f,
                                 0.96f, 0.97f, 0.98f, 0.18f, 0.22f, 0.28f);
            wildlife_push_vflock(birds, &nBirds, 2, t,
                                 camX * 0.35f + 800.0f, baseH + 1150.0f + liftY, camZ * 0.35f - 600.0f,
                                 6600.0f, 5900.0f, -0.052f, 3.2f, 440.0f, 240.0f,
                                 94.0f * scVis, 5.2f, 0.74f, 450.0f,
                                 0.96f, 0.97f, 0.98f, 0.18f, 0.22f, 0.28f);
        } else if (lvl == 3 || lvl == 8) {
            wildlife_push_vflock(birds, &nBirds, 5, t,
                                 camX * 0.45f, camY + 1450.0f + liftY, camZ * 0.45f,
                                 6000.0f, 5400.0f, 0.058f, 1.0f, 420.0f, 240.0f,
                                 90.0f * scVis, 5.4f, 0.70f, 420.0f,
                                 0.96f, 0.96f, 0.95f, 0.28f, 0.42f, 0.66f);
            for (int k = 0; k < 2; k++) {
                wildlife_push_flyer(birds, &nBirds, 12, t,
                                    camX * 0.50f, camY + 1050.0f + 420.0f * (float) k + liftY, camZ * 0.50f,
                                    4800.0f + 700.0f * (float) k, 4400.0f,
                                    0.055f * (k == 0 ? 1.0f : -1.0f), (float) k * 2.9f + 0.4f, 360.0f, 200.0f,
                                    90.0f * scVis, 4.8f, 0.80f,
                                    0.86f, 0.60f, 0.22f, 0.34f, 0.20f, 0.08f);
            }
        } else if (lvl == 6 || lvl == 7) {
            wildlife_push_vflock(birds, &nBirds, 4, t,
                                 camX * 0.40f, fmaxf(camY + 1200.0f, 1900.0f) + liftY, camZ * 0.40f,
                                 5400.0f, 4800.0f, 0.064f, 0.9f, 320.0f, 180.0f,
                                 80.0f * scVis, 6.2f, 0.56f, 380.0f,
                                 0.94f, 0.96f, 1.00f, 0.34f, 0.46f, 0.68f);
        } else if (lvl == 9) {
            for (int k = 0; k < 3; k++) {
                float dir = (k & 1) ? 1.0f : -1.0f;
                wildlife_push_flyer(birds, &nBirds, 12, t,
                                    0.0f, 2450.0f + 340.0f * (float) k + liftY, 0.0f,
                                    4800.0f + 680.0f * (float) k, 4400.0f + 520.0f * (float) (k & 1),
                                    dir * (0.052f + 0.008f * (float) k), (float) k * 2.1f + 0.2f, 300.0f, 180.0f,
                                    92.0f * scVis, 4.6f, 0.84f,
                                    0.82f, 0.54f, 0.22f, 0.30f, 0.16f, 0.08f);
            }
        }
    }

    // === PART C: SOARING NOCTURNAL 3D BATS (NIGHT SKIES, BIG BOO'S HAUNT & CASTLE COURTYARD!) ===
    if (batVis > 0.02f) {
        const float dropY = (1.0f - batVis) * 1100.0f;
        const float scBat = 0.28f + 0.72f * batVis;
        int count = (lvl == 10 || lvl == 11) ? 8 : (lvl == 1 ? 6 : 5);

        for (int k = 0; k < count; k++) {
            float dir = (k & 1) ? 1.0f : -1.0f;
            float cx, cy, cz, rx, rz;
            if (lvl == 1) {
                cx = 0.0f;
                cz = -2200.0f;
                cy = 2150.0f + 260.0f * (float) (k % 3) + dropY;
                rx = 4200.0f + 480.0f * (float) (k % 3);
                rz = 3600.0f + 420.0f * (float) ((k + 1) % 3);
            } else if (lvl == 10 || lvl == 11) {
                cx = camX * 0.35f;
                cz = camZ * 0.35f;
                cy = fmaxf(camY + 420.0f, 650.0f) + 165.0f * (float) (k % 4) + dropY;
                rx = 1450.0f + 320.0f * (float) (k % 3);
                rz = 1300.0f + 280.0f * (float) ((k + 1) % 3);
            } else {
                cx = camX * 0.45f;
                cz = camZ * 0.45f;
                cy = fmaxf(camY + 850.0f, 1200.0f) + 220.0f * (float) (k % 3) + dropY;
                rx = 2900.0f + 480.0f * (float) (k % 3);
                rz = 2600.0f + 420.0f * (float) ((k + 1) % 3);
            }

            float spd = dir * (0.14f + 0.022f * (float) (k % 3));
            float weave = (lvl == 10 || lvl == 11) ? 280.0f : 380.0f;
            float yAmp = 130.0f + 30.0f * (float) (k % 3);
            float sc = (44.0f + 6.0f * (float) (k % 3)) * scBat;
            float fq = 11.0f + 1.1f * (float) (k % 3);
            wildlife_push_flyer(bats, &nBats, 13, t,
                                cx, cy, cz, rx, rz, spd, (float) k * 1.65f + 0.25f, weave, yAmp,
                                sc, fq, 0.18f,
                                0.11f, 0.10f, 0.14f,
                                0.17f, 0.13f, 0.21f);
        }
    }

    if (nBirds == 0 && nBats == 0) {
        return;
    }

    next_view(sScene.scene.buffer, 0, 0, sSceneWidth, sSceneHeight, BGFX_CLEAR_NONE, 0);
    sViewportChanged = true;
    // Double-sided solid 3D rendering (no backface culling, identical to SOLID_STATE plants)
    // so thin & folded wings stay 100% solid and never look transparent from any camera angle!
    const uint64_t wildlifeState = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z
        | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_MSAA;
    submit_vista_mesh_state(VISTA_MESH_BIRD, birds, nBirds, u, wildlifeState);
    submit_vista_mesh_state(VISTA_MESH_BAT,  bats,  nBats,  u, wildlifeState);
}
