// Part of gfx_bgfx.c: True 3D "World Beyond" distant scenery.
// Multi-tier sculpted alpine mountain ranges, rolling green foothills, grounded village cottages
// with chimney smoke, castle watchtowers, calm-day hot-air balloons, organic floating cliff
// islands with true alpha-blended parabolic waterfalls & mist plumes, and faithful distant 3D
// landmarks connecting neighboring worlds across the horizon.

#define MAX_VISTA_INSTANCES 128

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

// Exact world-space Y of the painted SM64 skybox horizon (l.p == 0 in sky.sh) at horizontal distance `dist`
static float vista_skybox_horizon_y(const struct SceneEffects *scene, float sky_center, float dist) {
    float hor_view_y = -sky_center * scene->tan_half_fov;
    float dy = hor_view_y * scene->axes[1][1] - scene->axes[1][2];
    float len2 = 1.0f + hor_view_y * hor_view_y;
    float dxz = sqrtf(fmaxf(len2 - dy * dy, 0.0625f));
    float slope = fminf(fmaxf(dy / dxz, -0.45f), 0.45f);
    return scene->camera[1] + slope * dist;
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
    float u[8][4] = { { 0 } };
    for (int i = 0; i < 3; i++) {
        u[0][i] = sky_u[2][i]; // exact HORIZON.rgb
        u[1][i] = sky_u[1][i]; // exact TOP.rgb
        u[2][i] = day->active ? day->under[i] : (i == 0 ? 0.66f : i == 1 ? 0.74f : 0.88f);
        u[3][i] = sky_u[4][i]; // exact HAZE.rgb
        u[4][i] = day->active ? day->sun[i] : scene->day.light_from[i];
        // u[7]: EXACT same level haze color & density as fs_final.sc u_effects[1] so distant 3D landmarks
        // ALWAYS carry >= the atmospheric haze of the farthest playable SM64 platforms in front of them!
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
    u[6][0] = sky_center;
    u[7][3] = configHaze ? scene->haze_density : 0.0f;
    // Horizon shoreline / soft alpha feathering (ZERO hard horizontal cuts in ANY level, including Wing Cap flight!)
    // Biomes 1, 2, 6 share BACKGROUND_OCEAN_SKY (sea meets sky at l.p == 0.0):
    //   smoothly blend coastal shore + rippled water reflection from l.p = +0.008 down to -0.028!
    // Biome 5 (SSL desert): feather smoothly into desert sand horizon across l.p = +0.006..-0.030
    // Biome 4 (CCM/SL snow): feather smoothly into alpine valley mist across l.p = -0.02..-0.14
    // Biome 3 (Sky levels above clouds): no horizon clip (-10.0)
    if (biome == 1 || biome == 2 || biome == 6) {
        u[6][1] = -0.028f;
        u[6][2] = 1.0f;
        u[6][3] = 1.0f; // ocean waterline mode (coast + surf + rippled water reflection)
    } else if (biome == 5) {
        u[6][1] = -0.030f;
        u[6][2] = 0.80f;
        u[6][3] = 0.0f; // desert sand horizon feather
    } else if (biome == 4) {
        u[6][1] = -0.14f;
        u[6][2] = 0.65f;
        u[6][3] = 0.0f; // snowy valley mist feather
    } else {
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
    struct VistaInstance fortresses[4], castles[4], spiralPeaks[4];
    int nFoot = 0, nMtn = 0, nHouses = 0, nTowers = 0, nIslands = 0;
    int nPyramids = 0, nBalloons = 0, nShips = 0, nFalls = 0;
    int nFort = 0, nCastle = 0, nSpiral = 0;

    if (biome == 1 || biome == 2) {
        // === BIOME 1 (CASTLE GROUNDS) & BIOME 2 (LEVEL 1 — BOB-OMB BATTLEFIELD) ===
        const bool lockHorizon = (biome == 2);
        const float ox = lockHorizon ? camX : 0.0f;
        const float oz = lockHorizon ? camZ : 0.0f;

        // 1. Far Majestic Multi-Peak Alpine Mountain Range (deep atmospheric tier)
        const int mtnCount = 16;
        for (int k = 0; k < mtnCount; k++) {
            float a = (float) k * (6.2831853f / (float) mtnCount) + 0.14f * sinf((float) k * 2.3f);
            float dist = 42500.0f + 8500.0f * (0.5f + 0.5f * sinf((float) k * 1.9f + 0.5f));
            float sXZ  = 16200.0f + 4600.0f * (0.5f + 0.5f * cosf((float) k * 2.7f));
            float sY   = (biome == 1 ? 10600.0f : 8200.0f) + 3800.0f * (0.5f + 0.5f * sinf((float) k * 3.1f + 0.9f));
            float baseY = lockHorizon ? (vista_skybox_horizon_y(scene, sky_center, dist) - 950.0f) : -1250.0f;
            float snowAmt = (sY > (biome == 1 ? 11600.0f : 9400.0f)) ? 1.0f : 0.48f;
            float tone = 0.5f + 0.5f * sinf((float) k * 1.7f);
            vista_push(mountains, &nMtn, ox + cosf(a) * dist, baseY, oz + sinf(a) * dist, sXZ, sY, a + 0.7f * k, 0.0f, 0.0f,
                       0.22f + 0.06f * tone, 0.36f + 0.06f * tone, 0.22f + 0.05f * tone, 0,
                       0.38f + 0.05f * tone, 0.38f + 0.04f * tone, 0.40f + 0.05f * tone, snowAmt);
        }

        // 2. Mid-Distance Wooded Mountain Ridges (bridges foothills -> alpine peaks smoothly!)
        const int midCount = 10;
        for (int k = 0; k < midCount; k++) {
            float a = (float) k * (6.2831853f / (float) midCount) + 0.31f;
            float dist = 31500.0f + 4200.0f * (0.5f + 0.5f * cosf((float) k * 2.4f));
            float sXZ  = 12800.0f + 3200.0f * (0.5f + 0.5f * sinf((float) k * 1.9f));
            float sY   = (biome == 1 ? 6800.0f : 5200.0f) + 1800.0f * (0.5f + 0.5f * sinf((float) k * 2.7f));
            float baseY = lockHorizon ? (vista_skybox_horizon_y(scene, sky_center, dist) - 750.0f) : -900.0f;
            float tone = 0.5f + 0.5f * cosf((float) k * 1.5f);
            vista_push(mountains, &nMtn, ox + cosf(a) * dist, baseY, oz + sinf(a) * dist, sXZ, sY, a + 1.1f * k, 0.0f, 0.0f,
                       0.20f + 0.05f * tone, 0.42f + 0.06f * tone, 0.17f + 0.04f * tone, 0,
                       0.37f, 0.36f, 0.35f, 0.0f);
        }

        // 3. Broad Rolling Emerald Foothills framing the valley
        const int footCount = 14;
        for (int k = 0; k < footCount; k++) {
            float a = (float) k * (6.2831853f / (float) footCount) + 0.16f * cosf((float) k * 1.5f);
            float dist = 21200.0f + 3200.0f * (0.5f + 0.5f * cosf((float) k * 2.1f));
            float sXZ  = 8800.0f + 2200.0f * (0.5f + 0.5f * sinf((float) k * 1.7f));
            float sY   = (biome == 1 ? 4250.0f : 3150.0f) + 950.0f * (0.5f + 0.5f * cosf((float) k * 2.9f));
            float baseY = lockHorizon ? (vista_skybox_horizon_y(scene, sky_center, dist) - 550.0f) : -520.0f;
            float v = 0.5f + 0.5f * sinf((float) k * 2.3f);
            vista_push(foothills, &nFoot, ox + cosf(a) * dist, baseY, oz + sinf(a) * dist, sXZ, sY, a + 0.4f, 0.0f, 0.0f,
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
                float faceYaw = atan2f(ox - wx, oz - wz) + 0.35f * (float) (h - 1);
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
            vista_push(towers, &nTowers, wx, wy - sc * 0.14f, wz, sc, sc * 1.18f, atan2f(ox - wx, oz - wz), 0.0f, 0.0f,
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
                float dist = 25000.0f + 4200.0f * (float) k;
                float baseBy = lockHorizon ? (vista_skybox_horizon_y(scene, sky_center, dist) + 5200.0f) : 7400.0f;
                float by = baseBy + 1150.0f * (float) k - dropY;
                float sc = (520.0f + 75.0f * (float) k) * (0.65f + 0.35f * balloonVis);
                vista_push(balloons, &nBalloons, ox + cosf(a) * dist, by, oz + sinf(a) * dist, sc, sc, a,
                           110.0f * balloonVis, (float) k * 2.3f,
                           balP[k][0], balP[k][1], balP[k][2], 5, balA[k][0], balA[k][1], balA[k][2], 0.0f);
            }
        }

        // 7. WORLD-CONNECTING DISTANT LANDMARKS!
        if (lvl == 1) {
            // In Castle Grounds: ONE subtle, poetic high-altitude floating sky island far in the clouds
            // with a realistic translucent mist-dissolving waterfall!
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
            // In Level 1 (Bob-omb Battlefield):
            // (A) High & distant in the clouds: Level 2 (Whomp's Fortress) perched on a floating crag with cascading waterfall!
            {
                const float a = -2.25f;
                const float dist = 36500.0f;
                const float horY = vista_skybox_horizon_y(scene, sky_center, dist);
                const float fy = horY + 11400.0f;
                const float sc = 2650.0f;
                const float fx = camX + cosf(a) * dist, fz = camZ + sinf(a) * dist;
                const float faceYaw = atan2f(camX - fx, camZ - fz) + 0.35f;
                vista_push(fortresses, &nFort, fx, fy, fz, sc, sc * 0.95f, faceYaw, 75.0f, 1.2f,
                           0.62f, 0.63f, 0.66f, 9, 0.46f, 0.42f, 0.38f, 0.0f);
                vista_push(waterfalls, &nFalls, fx, fy, fz, sc * 1.10f, sc * 0.95f, faceYaw - 0.55f, 75.0f, 1.2f,
                           0.74f, 0.89f, 0.98f, 8, 0.96f, 0.98f, 1.00f, 0.85f);
            }
            // (B) Across the opposite emerald valley: the distant white spires & red roofs of the Royal Castle!
            if (nFoot > 11) {
                float wx, wy, wz;
                foothill_point_world(&foothills[11], 0.0f, 0.0f, &wx, &wy, &wz);
                const float sc = 960.0f;
                vista_push(castles, &nCastle, wx, wy - sc * 0.10f, wz, sc, sc * 1.05f, atan2f(camX - wx, camZ - wz), 0.0f, 0.0f,
                           0.78f, 0.24f, 0.22f, 10, 0.95f, 0.82f, 0.34f, 0.0f);
            }
        }
    } else if (biome == 6) {
        // === BIOME 6 (TTM & THI): OCEAN ARCHIPELAGO RISING CLEANLY OUT OF THE EXACT SEA HORIZON ===
        static const float islAng[7]  = { 0.28f, 1.18f, 2.15f, 3.05f, 4.02f, 4.95f, 5.78f };
        static const float islDist[7] = { 41000.0f, 47000.0f, 39000.0f, 51000.0f, 43000.0f, 49000.0f, 44000.0f };
        static const float islW[7]    = { 11500.0f, 14500.0f, 9800.0f, 15800.0f, 12200.0f, 13800.0f, 10600.0f };
        static const float islH[7]    = {  4600.0f,  6800.0f, 3900.0f,  7400.0f,  5200.0f,  6100.0f,  4300.0f };
        for (int k = 0; k < 7; k++) {
            float a = islAng[k];
            float dist = islDist[k];
            float horY = vista_skybox_horizon_y(scene, sky_center, dist);
            float h = islH[k];
            float w = islW[k];
            float snowAmt = (h > 6400.0f) ? 0.78f : 0.0f;
            float tone = 0.5f + 0.5f * sinf((float) k * 1.9f);
            float ix = camX + cosf(a) * dist, iz = camZ + sinf(a) * dist;
            // In Tiny-Huge Island (lvl==5), island #3 is unmistakably Tall, Tall Mountain with its distant waterfall!
            if (lvl == 5 && k == 3) {
                h = 8800.0f;
                snowAmt = 0.35f;
                float faceYaw = atan2f(camX - ix, camZ - iz);
                vista_push(waterfalls, &nFalls, ix, horY + h * 0.58f, iz, w * 0.24f, h * 0.26f, faceYaw, 0.0f, 0.0f,
                           0.72f, 0.88f, 0.98f, 8, 0.96f, 0.98f, 1.00f, 0.78f);
            }
            // Embedded deeply into the sea (-900u) so the shoreline & rippled reflection seamlessly meet the ocean!
            vista_push(mountains, &nMtn, ix, horY - 900.0f, iz, w, h, a + 0.8f * k, 0.0f, 0.0f,
                       0.18f + 0.05f * tone, 0.48f + 0.06f * tone, 0.24f + 0.05f * tone, 0,
                       0.34f + 0.04f * tone, 0.40f + 0.04f * tone, 0.42f + 0.05f * tone, snowAmt);
        }
        // Subtle distant high floating island with waterfall far over the open sea
        {
            const float a = -0.82f;
            const float dist = 46000.0f;
            const float horY = vista_skybox_horizon_y(scene, sky_center, dist);
            const float iy = horY + 13200.0f;
            const float sc = 2400.0f;
            const float ix = camX + cosf(a) * dist, iz = camZ + sinf(a) * dist;
            const float faceYaw = atan2f(camX - ix, camZ - iz);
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
                float horY = vista_skybox_horizon_y(scene, sky_center, dist);
                float sc = 560.0f * (0.65f + 0.35f * balloonVis);
                vista_push(balloons, &nBalloons, camX + cosf(a) * dist, horY + 5400.0f + 1200.0f * (float) k - dropY,
                           camZ + sinf(a) * dist, sc, sc, a, 110.0f * balloonVis, (float) k * 2.1f,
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
            // Realistic translucent alpha-blended waterfall & mist plume on every 2nd sky island!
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
        // In Level 2 (Whomp's Fortress): glimpse Level 1's terraced spiral mountain down in the distant valley!
        if (lvl == 3) {
            const float a = 0.92f;
            const float dist = 38000.0f;
            vista_push(spiralPeaks, &nSpiral, camX + cosf(a) * dist, skyRefY - 7200.0f, camZ + sinf(a) * dist,
                       12500.0f, 7600.0f, a, 0.0f, 0.0f,
                       0.22f, 0.50f, 0.16f, 7, 0.38f, 0.32f, 0.24f, 0.0f);
        }
        // Two curved wooden Sky Airships cruising across the sky kingdom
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
        // === BIOME 4 (CCM & SL): HORIZON-LOCKED SNOWY ALPINE PEAKS & GROUNDED WINTER COTTAGES ===
        for (int k = 0; k < 16; k++) {
            float a = (float) k * (6.2831853f / 16.0f) + 0.14f * sinf((float) k * 2.5f);
            float dist = 34000.0f + 8500.0f * (float) (k % 3);
            float sXZ  = 12400.0f + 4000.0f * (float) (k % 2);
            float sY   = 7600.0f + 3800.0f * (0.5f + 0.5f * sinf((float) k * 2.9f));
            float horY = vista_skybox_horizon_y(scene, sky_center, dist);
            vista_push(mountains, &nMtn, camX + cosf(a) * dist, horY - 1900.0f, camZ + sinf(a) * dist, sXZ, sY, a + 0.5f * k, 0.0f, 0.0f,
                       0.34f, 0.44f, 0.58f, 0, 0.30f, 0.36f, 0.48f, 2.0f);
        }
        for (int k = 0; k < 8; k++) {
            float a = (float) k * (6.2831853f / 8.0f) + 0.35f;
            float dist = 21500.0f + 3000.0f * (float) (k & 1);
            float horY = vista_skybox_horizon_y(scene, sky_center, dist);
            vista_push(foothills, &nFoot, camX + cosf(a) * dist, horY - 1400.0f, camZ + sinf(a) * dist, 7800.0f, 3000.0f, a, 0.0f, 0.0f,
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
        // === BIOME 5 (SSL): HORIZON-LOCKED DESERT PYRAMIDS, SANDSTONE RIDGES & OBELISKS ===
        for (int k = 0; k < 14; k++) {
            float a = (float) k * (6.2831853f / 14.0f) + 0.1f;
            float dist = 36000.0f + 6500.0f * (float) (k & 1);
            float horY = vista_skybox_horizon_y(scene, sky_center, dist);
            vista_push(mountains, &nMtn, camX + cosf(a) * dist, horY - 700.0f, camZ + sinf(a) * dist,
                       11500.0f, 3800.0f + 1800.0f * (float) (k % 2), a, 0.0f, 0.0f,
                       0.76f, 0.58f, 0.34f, 0, 0.62f, 0.44f, 0.25f, 0.0f);
        }
        for (int k = 0; k < 9; k++) {
            float a = (float) k * (6.2831853f / 9.0f) + 0.25f;
            float dist = 21500.0f + 6400.0f * (float) (k % 3);
            float sXZ  = 3400.0f + 1900.0f * (float) (k % 2);
            float sY   = 3200.0f + 2200.0f * (0.5f + 0.5f * cosf((float) k * 2.1f));
            float horY = vista_skybox_horizon_y(scene, sky_center, dist);
            vista_push(pyramids, &nPyramids, camX + cosf(a) * dist, horY - 350.0f, camZ + sinf(a) * dist, sXZ, sY, a + 0.785f, 0.0f, 0.0f,
                       0.80f, 0.62f, 0.36f, 4, 0.96f, 0.80f, 0.30f, 0.0f);
        }
        for (int k = 0; k < 5; k++) {
            float a = (float) k * (6.2831853f / 5.0f) + 0.65f;
            float dist = 19500.0f + 2600.0f * (float) (k & 1);
            float horY = vista_skybox_horizon_y(scene, sky_center, dist);
            vista_push(pyramids, &nPyramids, camX + cosf(a) * dist, horY - 280.0f, camZ + sinf(a) * dist,
                       640.0f, 3800.0f + 800.0f * (float) (k % 2), a, 0.0f, 0.0f,
                       0.74f, 0.56f, 0.33f, 4, 0.96f, 0.82f, 0.32f, 0.0f);
        }
    }

    // Pass 1: Sculpted 3D distant terrain, villages, floating islands & interconnected landmarks.
    // Terrain meshes (mountains, foothills, pyramids) enable alpha-blending whenever horizon feathering
    // is active so coastlines, ocean reflections & desert/snow horizons NEVER have a hard horizontal cut!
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
