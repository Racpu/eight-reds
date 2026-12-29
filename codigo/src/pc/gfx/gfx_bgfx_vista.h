// Part of gfx_bgfx.c: True 3D "World Beyond" distant scenery.
// Multi-tier sculpted alpine mountain ranges, rolling green foothills, grounded village cottages
// with chimney smoke, castle watchtowers, calm-day hot-air balloons, organic floating cliff
// islands with true alpha-blended parabolic waterfalls & mist plumes, and faithful distant 3D
// landmarks connecting neighboring worlds across the horizon.

#define MAX_VISTA_INSTANCES 192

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
    VISTA_MESH_BIRD,          // Living 3D animated Odyssey bird (perched/ground songbirds & macaws)
    VISTA_MESH_FLOCK_BIRD,    // Sleek swept-wing migratory 3D bird (overhead & horizon V-formations!)
    VISTA_MESH_BAT,           // Living 3D animated nocturnal bat (night skies, BBH, Courtyard)
    VISTA_MESH_PUFF,          // Soft volumetric wing-wash dust / snow / mist puff
    VISTA_MESH_FEATHER,       // Tiny fluttering plumage feather on bird takeoff
    VISTA_MESH_FISH,          // Living 3D animated underwater fish (koi, reef fish & alpine trout schools!)
    VISTA_MESH_WATER_BOMB,    // Silky-smooth 36x22 iridescent liquid soap/water bubble sphere!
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

    // 14. MESH_BIRD: Super Mario Odyssey Style Plump Macaw / Songbird!
    //     Chubby egg-shaped body seamlessly flowing into a big friendly head, curved macaw beak,
    //     huge glossy 3D eyes, long jaunty tapered tail, thick rounded paddle wings & cute orange feet!
    {
        b.nv = b.ni = 0;
        // Part 0: Super plump egg-shaped body + seamless round head (y=0.06 at belly bottom, y=0.91 at crown!)
        const float bz[11]  = { -0.44f, -0.34f, -0.18f,  0.00f,  0.16f,  0.28f,  0.38f,  0.48f,  0.56f,  0.61f,  0.63f };
        const float brx[11] = {  0.06f,  0.22f,  0.36f,  0.43f,  0.42f,  0.38f,  0.35f,  0.31f,  0.23f,  0.12f,  0.001f };
        const float bry[11] = {  0.06f,  0.21f,  0.35f,  0.40f,  0.40f,  0.38f,  0.35f,  0.31f,  0.23f,  0.12f,  0.001f };
        const float byc[11] = {  0.34f,  0.36f,  0.40f,  0.46f,  0.50f,  0.54f,  0.58f,  0.60f,  0.59f,  0.57f,  0.55f };
        vb_add_z_loft(&b, bz, brx, bry, byc, 11, 16, 0.0f);
        // Subtle cute soft crown ridge atop back of head
        vb_add_puff(&b, 0.0f, 0.88f, 0.36f, 0.075f, 0.065f, 0.12f, 8, 4, 0.0f);
        // Part 1: Iconic curved/hooked Odyssey macaw beak (upper hooked bill + tucked lower mandible!)
        const float kz[4]   = { 0.53f, 0.66f, 0.78f, 0.87f };
        const float krx[4]  = { 0.145f, 0.115f, 0.065f, 0.001f };
        const float kry[4]  = { 0.135f, 0.105f, 0.055f, 0.001f };
        const float kyc[4]  = { 0.56f,  0.54f,  0.48f,  0.39f };
        vb_add_z_loft(&b, kz, krx, kry, kyc, 4, 10, 1.0f);
        const float lz[3]   = { 0.50f, 0.62f, 0.71f };
        const float lrx[3]  = { 0.105f, 0.070f, 0.001f };
        const float lry[3]  = { 0.072f, 0.045f, 0.001f };
        const float lyc[3]  = { 0.43f,  0.42f,  0.42f };
        vb_add_z_loft(&b, lz, lrx, lry, lyc, 3, 8, 1.0f);
        // Part 2: Long sleek jaunty tapered macaw tail (angling up cleanly with sky-blue tip!)
        const float tz[5]   = { -0.32f, -0.58f, -0.88f, -1.18f, -1.44f };
        const float trx[5]  = {  0.22f,  0.20f,  0.15f,  0.10f,  0.03f };
        const float try_[5] = {  0.065f, 0.052f, 0.038f, 0.024f, 0.012f };
        const float tyc[5]  = {  0.30f,  0.35f,  0.42f,  0.49f,  0.55f };
        vb_add_z_loft(&b, tz, trx, try_, tyc, 5, 10, 2.0f);
        // Part 3: Thick, plump, smooth rounded Odyssey paddle wings (built around shoulder pivot x=+-0.34, y=0.42, z=0.04)
        static const struct WingStation bw[6] = {
            { 0.30f,  0.30f, -0.26f, 0.42f, 0.135f },
            { 0.60f,  0.34f, -0.28f, 0.44f, 0.115f },
            { 0.92f,  0.30f, -0.28f, 0.44f, 0.092f },
            { 1.22f,  0.20f, -0.26f, 0.42f, 0.068f },
            { 1.46f,  0.06f, -0.22f, 0.40f, 0.046f },
            { 1.62f, -0.08f, -0.18f, 0.38f, 0.024f },
        };
        vb_add_wing_pair(&b, bw, 6, 3.0f);
        // Part 4: Cute compact golden-orange feet peeking beneath the chubby belly (y=0.0 at ground!)
        vb_add_box(&b, -0.14f, 0.07f,  0.04f, 0.036f, 0.07f, 0.036f, 4.0f);
        vb_add_box(&b,  0.14f, 0.07f,  0.04f, 0.036f, 0.07f, 0.036f, 4.0f);
        vb_add_box(&b, -0.14f, 0.022f, 0.12f, 0.068f, 0.022f, 0.12f, 4.0f);
        vb_add_box(&b,  0.14f, 0.022f, 0.12f, 0.068f, 0.022f, 0.12f, 4.0f);
        // Part 5: HUGE expressive glossy black Odyssey 3D eyes nestled inside the white cheek mask!
        vb_add_puff(&b, -0.265f, 0.62f, 0.48f, 0.076f, 0.086f, 0.076f, 10, 6, 5.0f);
        vb_add_puff(&b,  0.265f, 0.62f, 0.48f, 0.076f, 0.086f, 0.076f, 10, 6, 5.0f);
        sVista.meshes[VISTA_MESH_BIRD] = finish_vista_mesh(&b);
    }

    // 14B. MESH_FLOCK_BIRD: Sleek Aerodynamic Soaring Bird for Overhead & Horizon V-Formations!
    //      Outstretched forward neck & pointed beak (+Z = +1.42), compact short tail fan (-Z = -0.92),
    //      and long swept-back crescent gull wings (span +-2.16) — unmistakably points FORWARD at any distance!
    {
        b.nv = b.ni = 0;
        // Part 0: Streamlined aerodynamic torso flowing into an outstretched forward neck & sleek head
        const float fz[10]  = { -0.62f, -0.40f, -0.14f,  0.14f,  0.38f,  0.60f,  0.78f,  0.92f,  1.02f,  1.08f };
        const float frx[10] = {  0.07f,  0.16f,  0.22f,  0.24f,  0.19f,  0.13f,  0.12f,  0.13f,  0.09f,  0.001f };
        const float fry[10] = {  0.06f,  0.14f,  0.19f,  0.20f,  0.16f,  0.11f,  0.11f,  0.12f,  0.08f,  0.001f };
        const float fyc[10] = {  0.02f,  0.03f,  0.04f,  0.05f,  0.07f,  0.10f,  0.13f,  0.15f,  0.14f,  0.13f };
        vb_add_z_loft(&b, fz, frx, fry, fyc, 10, 12, 0.0f);
        // Part 1: Sleek straight forward beak (+Z = +1.00 .. +1.42)
        const float bkz[4]  = {  0.98f,  1.14f,  1.28f,  1.42f };
        const float bkr[4]  = {  0.068f, 0.048f, 0.026f, 0.001f };
        const float bky[4]  = {  0.13f,  0.125f, 0.115f, 0.10f };
        vb_add_z_loft(&b, bkz, bkr, bkr, bky, 4, 8, 1.0f);
        // Part 2: Compact flat fan tail (shorter than neck+beak so it NEVER reads backwards!)
        const float tlz[4]  = { -0.52f, -0.68f, -0.82f, -0.92f };
        const float tlx[4]  = {  0.12f,  0.20f,  0.24f,  0.16f };
        const float tly[4]  = {  0.032f, 0.024f, 0.018f, 0.010f };
        const float tlc[4]  = {  0.02f,  0.025f, 0.03f,  0.03f };
        vb_add_z_loft(&b, tlz, tlx, tly, tlc, 4, 8, 2.0f);
        // Part 3: Long graceful swept-back crescent gull wings (broad leading edge -> swept-back pointed tips!)
        static const struct WingStation fw[7] = {
            { 0.16f,  0.34f, -0.26f,  0.08f, 0.072f },
            { 0.52f,  0.38f, -0.24f,  0.12f, 0.060f },
            { 0.92f,  0.32f, -0.24f,  0.14f, 0.048f },
            { 1.32f,  0.14f, -0.34f,  0.10f, 0.036f },
            { 1.68f, -0.08f, -0.46f,  0.04f, 0.024f },
            { 1.96f, -0.30f, -0.56f, -0.01f, 0.014f },
            { 2.16f, -0.48f, -0.60f, -0.04f, 0.007f },
        };
        vb_add_wing_pair(&b, fw, 7, 3.0f);
        sVista.meshes[VISTA_MESH_FLOCK_BIRD] = finish_vista_mesh(&b);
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

    // 16. MESH_PUFF: Soft 3D volumetric sphere for wing-wash dust, snow powder & landing puffs
    {
        b.nv = b.ni = 0;
        vb_add_puff(&b, 0.0f, 0.0f, 0.0f, 1.0f, 0.82f, 1.0f, 10, 6, 0.0f);
        sVista.meshes[VISTA_MESH_PUFF] = finish_vista_mesh(&b);
    }

    // 17. MESH_FEATHER: Sleek tiny curved 3D plumage feather drifting in takeoff slipstream
    {
        b.nv = b.ni = 0;
        const float fz[5]   = { -0.70f, -0.35f,  0.00f,  0.38f,  0.72f };
        const float frx[5]  = {  0.02f,  0.19f,  0.24f,  0.16f,  0.01f };
        const float fry[5]  = {  0.015f, 0.032f, 0.036f, 0.028f, 0.012f };
        const float fyc[5]  = {  0.06f,  0.01f, -0.02f,  0.02f,  0.09f };
        vb_add_z_loft(&b, fz, frx, fry, fyc, 5, 6, 0.0f);
        sVista.meshes[VISTA_MESH_FEATHER] = finish_vista_mesh(&b);
    }

    // 18. MESH_FISH: Sleek Sculpted 3D Underwater Fish (streamlined body, swept fins, forked tail & glossy eyes!)
    {
        b.nv = b.ni = 0;
        // Part 0: Teardrop hydrodynamic fish body (+Z snout -> -Z narrow tail peduncle)
        const float bz[9]  = { -0.58f, -0.36f, -0.10f,  0.14f,  0.34f,  0.52f,  0.68f,  0.78f,  0.84f };
        const float brx[9] = {  0.045f, 0.115f, 0.195f, 0.235f, 0.225f, 0.190f, 0.130f, 0.065f, 0.001f };
        const float bry[9] = {  0.075f, 0.185f, 0.295f, 0.340f, 0.315f, 0.260f, 0.180f, 0.095f, 0.001f };
        const float byc[9] = {  0.00f,  0.00f,  0.01f,  0.02f,  0.02f,  0.01f,  0.00f, -0.01f, -0.01f };
        vb_add_z_loft(&b, bz, brx, bry, byc, 9, 12, 0.0f);
        // Part 1: Swept dorsal fin + twin angled pectoral fins
        const float dz[4]  = { -0.34f, -0.14f,  0.08f,  0.22f };
        const float drx[4] = {  0.014f, 0.022f, 0.024f, 0.012f };
        const float dry[4] = {  0.045f, 0.155f, 0.185f, 0.075f };
        const float dyc[4] = {  0.26f,  0.39f,  0.41f,  0.34f };
        vb_add_z_loft(&b, dz, drx, dry, dyc, 4, 6, 1.0f);
        static const struct WingStation pf[4] = {
            { 0.18f,  0.28f,  0.02f, -0.10f, 0.018f },
            { 0.34f,  0.20f, -0.08f, -0.15f, 0.014f },
            { 0.48f,  0.06f, -0.18f, -0.19f, 0.010f },
            { 0.56f, -0.06f, -0.22f, -0.21f, 0.006f },
        };
        vb_add_wing_pair(&b, pf, 4, 1.0f);
        // Part 2: Graceful tall forked tail fin (-0.52 .. -1.16)
        const float tz[4]  = { -1.16f, -0.94f, -0.72f, -0.52f };
        const float trx[4] = {  0.010f, 0.018f, 0.028f, 0.040f };
        const float try_[4] = { 0.36f,  0.29f,  0.18f,  0.08f };
        const float tyc[4] = {  0.00f,  0.00f,  0.00f,  0.00f };
        vb_add_z_loft(&b, tz, trx, try_, tyc, 4, 8, 2.0f);
        // Part 3: Expressive dark 3D fish eyes
        vb_add_puff(&b, -0.148f, 0.09f, 0.48f, 0.042f, 0.046f, 0.042f, 8, 5, 3.0f);
        vb_add_puff(&b,  0.148f, 0.09f, 0.48f, 0.042f, 0.046f, 0.042f, 8, 5, 3.0f);
        sVista.meshes[VISTA_MESH_FISH] = finish_vista_mesh(&b);
    }

    // 19. MESH_WATER_BOMB: Cinema-grade 64x40 high-definition liquid soap/water bubble sphere (zero facets!)
    {
        b.nv = b.ni = 0;
        vb_add_puff(&b, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 64, 40, 0.0f);
        sVista.meshes[VISTA_MESH_WATER_BOMB] = finish_vista_mesh(&b);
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
                       float pr, float pg, float pb, float kind,
                       float ar, float ag, float ab, float extra) {
    if (*count >= MAX_VISTA_INSTANCES) {
        return;
    }
    list[(*count)++] = (struct VistaInstance) {
        .pos_scale = { x, y, z, sXZ },
        .shape     = { sY, yaw, bobAmp, bobPhase },
        .primary   = { pr, pg, pb, kind },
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

static void wildlife_push_crossing_vflock(struct VistaInstance *list, int *count, int maxOut, int nBirds, float kindCode,
                                          float t, float midX, float midY, float midZ, float headingRad,
                                          float halfSpan, float cruiseSpd, float phaseFrac,
                                          float scale, float flapFreq, float glideRatio, float spacing,
                                          float pr, float pg, float pb, float ar, float ag, float ab);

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

    // Hot-air balloons & horizon flocks only fly in calm daytime / golden-hour skies (hide in rain, snowfalls & night!)
    const float snowFall = (scene->particles.weather == SCENE_WEATHER_SNOW) ? fminf(fmaxf(scene->particles.amount, 0.0f), 1.0f) : 0.0f;
    float badWeather  = fminf(1.0f, storm * 1.15f + u[5][0] * 0.85f + snowFall * 1.20f);
    float weatherHide = fminf(fmaxf((badWeather - 0.14f) / 0.34f, 0.0f), 1.0f);
    float nightHide   = fminf(fmaxf((night - 0.08f) / 0.36f, 0.0f), 1.0f);
    float balloonVis  = (1.0f - weatherHide) * (1.0f - nightHide);
    balloonVis = balloonVis * balloonVis * (3.0f - 2.0f * balloonVis);

    struct VistaInstance foothills[32], mountains[40], houses[32], towers[24], islands[24];
    struct VistaInstance pyramids[24], balloons[12], ships[4], waterfalls[24];
    struct VistaInstance fortresses[4], castles[4], spiralPeaks[4], seaDisk[1], horizonBirds[48];
    int nFoot = 0, nMtn = 0, nHouses = 0, nTowers = 0, nIslands = 0;
    int nPyramids = 0, nBalloons = 0, nShips = 0, nFalls = 0;
    int nFort = 0, nCastle = 0, nSpiral = 0, nSea = 0, nHorBirds = 0;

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

    // Distant Horizon Bird Flocks: straight, steady, swept-wing migratory V-formations gliding across all 4 horizon skies!
    if (balloonVis > 0.02f && biome >= 1 && biome <= 6) {
        const float ht = sTime;
        const float liftH = (1.0f - balloonVis) * 3200.0f;
        const float scH = 0.45f + 0.55f * balloonVis;
        const float baseY = (biome == 6) ? (seaY + 4200.0f)
                          : (biome == 3) ? 3800.0f
                          : (biome == 4) ? 3600.0f
                          : (biome == 5) ? 3300.0f
                          : 4200.0f;

        // Biome-matched crisp silhouettes & sunlit wing colors
        float p1[3] = { 0.90f, 0.28f, 0.20f }, a1[3] = { 0.14f, 0.22f, 0.36f }; // Scarlet/dark-tipped valley flock
        float p2[3] = { 0.95f, 0.96f, 0.99f }, a2[3] = { 0.20f, 0.26f, 0.36f }; // Bright white/slate soaring flock
        if (biome == 6) {
            p1[0] = 0.96f; p1[1] = 0.97f; p1[2] = 0.99f; a1[0] = 0.18f; a1[1] = 0.24f; a1[2] = 0.34f; // Sea gulls
            p2[0] = 0.24f; p2[1] = 0.34f; p2[2] = 0.48f; a2[0] = 0.10f; a2[1] = 0.14f; a2[2] = 0.22f; // Shearwaters
        } else if (biome == 4) {
            p1[0] = 0.95f; p1[1] = 0.97f; p1[2] = 1.00f; a1[0] = 0.26f; a1[1] = 0.38f; a1[2] = 0.56f; // Alpine doves
            p2[0] = 0.26f; p2[1] = 0.34f; p2[2] = 0.48f; a2[0] = 0.12f; a2[1] = 0.16f; a2[2] = 0.24f;
        } else if (biome == 5) {
            p1[0] = 0.46f; p1[1] = 0.34f; p1[2] = 0.22f; a1[0] = 0.18f; a1[1] = 0.14f; a1[2] = 0.10f; // Desert swifts/hawks
            p2[0] = 0.96f; p2[1] = 0.80f; p2[2] = 0.32f; a2[0] = 0.42f; a2[1] = 0.24f; a2[2] = 0.14f;
        }

        // 4 straight, rock-steady migratory lanes across North, South, East & West horizons (zero crabbing or weaving!)
        wildlife_push_crossing_vflock(horizonBirds, &nHorBirds, 48, 7, 16.0f, ht,
                                      0.0f, baseY + 1200.0f + liftH, -21500.0f, 1.48f,
                                      34000.0f, 940.0f, 0.32f,
                                      195.0f * scH, 4.0f, 0.72f, 640.0f,
                                      p2[0], p2[1], p2[2], a2[0], a2[1], a2[2]);
        wildlife_push_crossing_vflock(horizonBirds, &nHorBirds, 48, 7, 16.0f, ht,
                                      22500.0f, baseY + 2300.0f + liftH, 0.0f, -0.10f,
                                      36000.0f, 980.0f, 0.65f,
                                      210.0f * scH, 3.8f, 0.75f, 690.0f,
                                      p1[0], p1[1], p1[2], a1[0], a1[1], a1[2]);
        wildlife_push_crossing_vflock(horizonBirds, &nHorBirds, 48, 7, 16.0f, ht,
                                      0.0f, baseY + 1600.0f + liftH, 23000.0f, -1.64f,
                                      35000.0f, 920.0f, 0.18f,
                                      205.0f * scH, 3.9f, 0.74f, 660.0f,
                                      p2[0], p2[1], p2[2], a1[0], a1[1], a1[2]);
        wildlife_push_crossing_vflock(horizonBirds, &nHorBirds, 48, 6, 16.0f, ht,
                                      -24000.0f, baseY + 3200.0f + liftH, 0.0f, 3.04f,
                                      38000.0f, 1020.0f, 0.82f,
                                      220.0f * scH, 3.6f, 0.78f, 720.0f,
                                      0.24f, 0.28f, 0.36f, 0.12f, 0.14f, 0.20f);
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
    submit_vista_mesh_state(VISTA_MESH_FLOCK_BIRD,  horizonBirds, nHorBirds, u,
                            BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_MSAA);

    // Pass 2: True alpha-blended translucent parabolic waterfalls & billowing mist plumes!
    submit_vista_translucent(VISTA_MESH_WATERFALL, waterfalls, nFalls, u);

    // Clear ONLY depth so the playable SM64 level renders cleanly in front of the 3D World Beyond!
    next_view(sScene.scene.buffer, 0, 0, sSceneWidth, sSceneHeight, BGFX_CLEAR_DEPTH, 0);
    bgfx_touch(sView);
    sViewportChanged = true;
}

// Evaluates a smooth, organic sweeping 3D thermal flight trajectory (zero S-kinks or pinched loops!)
static void wildlife_eval_path(float t, float cx, float cy, float cz, float rx, float rz,
                               float speed, float phase, float weave, float yAmp, float *ox, float *oy, float *oz) {
    float a = t * speed + phase;
    float rMod = 1.0f + (weave / fmaxf(rx, 1000.0f)) * sinf(a * 2.0f + phase * 0.7f) * 0.60f;
    *ox = cx + cosf(a) * (rx * rMod);
    *oz = cz + sinf(a) * (rz * rMod);
    *oy = cy + sinf(a + phase * 1.1f) * yAmp + cosf(a * 2.0f + phase * 0.5f) * (yAmp * 0.22f);
}

// Smooth flap-then-glide wing hinge angle (radians) at 60 FPS — crisp, solid, never blurry!
static float wildlife_flap_angle(float t, float freq, float phase, float glideRatio, bool isBat) {
    float cyc = sinf(t * 0.52f + phase * 1.37f);
    float g = fminf(fmaxf((cyc + 0.28f) / 0.56f, 0.0f), 1.0f);
    g = g * g * (3.0f - 2.0f * g);
    float env = 1.0f - glideRatio * (1.0f - g);
    float beat = sinf(t * freq + phase);
    float amp = isBat ? 0.74f : 0.62f;
    float dihedral = isBat ? 0.05f : 0.14f;
    return beat * amp * env + dihedral * (1.0f - env);
}

// Pushes a sleek, 100% straight-line migratory V-formation gliding steadily across the sky!
// Zero sideways crabbing, zero irregular wobbling, zero backward silhouette:
// every bird travels strictly along (sin(headingRad), climbSlope, cos(headingRad)) in classic V-formation!
static void wildlife_push_crossing_vflock(struct VistaInstance *list, int *count, int maxOut, int nBirds, float kindCode,
                                          float t, float midX, float midY, float midZ, float headingRad,
                                          float halfSpan, float cruiseSpd, float phaseFrac,
                                          float scale, float flapFreq, float glideRatio, float spacing,
                                          float pr, float pg, float pb, float ar, float ag, float ab) {
    const float fx = sinf(headingRad);
    const float fz = cosf(headingRad);
    const float rxv = fz;
    const float rzv = -fx;

    const float totalSpan = halfSpan * 2.0f;
    const float period = totalSpan / fmaxf(cruiseSpd, 60.0f);
    float u = fmodf(t / period + phaseFrac, 1.0f);
    if (u < 0.0f) {
        u += 1.0f;
    }
    const float sLeader = (u - 0.5f) * totalSpan;
    const float climbSlope = 0.022f * sinf(headingRad * 2.3f + phaseFrac * 6.2831853f);
    const float pitch = atanf(climbSlope);

    for (int k = 0; k < nBirds && *count < maxOut; k++) {
        int rank = (k + 1) / 2;
        float side = (k == 0) ? 0.0f : ((k & 1) ? 1.0f : -1.0f);
        float back = (float) rank * spacing * 1.12f;
        float lat  = side * (float) rank * spacing * 0.90f;
        float s = sLeader - back;

        float edgeDist = halfSpan - fabsf(s);
        if (edgeDist <= 0.0f) {
            continue;
        }
        float edgeFade = fminf(edgeDist / (halfSpan * 0.18f), 1.0f);
        edgeFade = edgeFade * edgeFade * (3.0f - 2.0f * edgeFade);

        float bx = midX + fx * s + rxv * lat;
        float bz = midZ + fz * s + rzv * lat;
        float by = midY + s * climbSlope + (float) rank * 10.0f * ((k & 1) ? 1.0f : -0.6f);

        float sc = scale * edgeFade * (0.95f + 0.05f * cosf((float) k * 1.7f));
        if (sc < 4.0f) {
            continue;
        }
        float fq = flapFreq * (0.95f + 0.05f * sinf((float) k * 2.1f));
        float wingAng = wildlife_flap_angle(t, fq, phaseFrac * 19.0f + (float) k * 1.15f, glideRatio, false);
        vista_push(list, count, bx, by, bz, sc, pitch, headingRad, 0.0f, wingAng,
                   pr, pg, pb, kindCode, ar, ag, ab, 0.0f);
    }
}

static float wildlife_angle_wrap(float a) {
    while (a >  3.1415926f) a -= 6.2831853f;
    while (a < -3.1415926f) a += 6.2831853f;
    return a;
}

// Pushes a single soaring 3D bird or bat with true 3D pitch, tangent yaw, turn banking & rigid wing hinge!
static void wildlife_push_flyer(struct VistaInstance *list, int *count, float kindCode,
                                float t, float cx, float cy, float cz, float rx, float rz,
                                float speed, float phase, float weave, float yAmp,
                                float scale, float flapFreq, float glideRatio,
                                float pr, float pg, float pb, float ar, float ag, float ab) {
    const float dt = 0.08f;
    float x0, y0, z0, xm, ym, zm, xp, yp, zp;
    wildlife_eval_path(t,      cx, cy, cz, rx, rz, speed, phase, weave, yAmp, &x0, &y0, &z0);
    wildlife_eval_path(t - dt, cx, cy, cz, rx, rz, speed, phase, weave, yAmp, &xm, &ym, &zm);
    wildlife_eval_path(t + dt, cx, cy, cz, rx, rz, speed, phase, weave, yAmp, &xp, &yp, &zp);

    float vx = (xp - xm) / (2.0f * dt);
    float vy = (yp - ym) / (2.0f * dt);
    float vz = (zp - zm) / (2.0f * dt);
    float ax = (xp - 2.0f * x0 + xm) / (dt * dt);
    float az = (zp - 2.0f * z0 + zm) / (dt * dt);
    float spd = sqrtf(vx * vx + vz * vz);
    float yaw = (spd > 1e-3f) ? atan2f(vx, vz) : 0.0f;
    float pitch = fminf(fmaxf(atan2f(vy, fmaxf(spd, 20.0f)), -0.34f), 0.34f);

    float aLeft = (spd > 1e-3f) ? ((ax * vz - az * vx) / spd) : 0.0f;
    bool isBat = (kindCode > 12.5f);
    float bank = fminf(fmaxf(-aLeft * (isBat ? 0.00050f : 0.00068f), -0.44f), 0.44f);
    float wingAng = wildlife_flap_angle(t, flapFreq, phase * 3.17f, glideRatio, isBat);

    vista_push(list, count, x0, y0, z0, scale, pitch, yaw, bank, wingAng,
               pr, pg, pb, kindCode, ar, ag, ab, 0.0f);
}

// === LIVING ODYSSEY-STYLE 3D WILDLIFE AI (TRUE 60 FPS SMOOTHNESS) ===
// Ground & perched birds naturally walk/hop, peck the ground, look around, stretch & flutter their
// colorful rainbow wings, react with Alert -> Hop-Launch -> 3D Pitched Flight -> Landing Flare!

#define MAX_WILDLIFE_PERCHES 160

enum PerchState { PERCH_IDLE = 0, PERCH_ALERT, PERCH_TAKEOFF, PERCH_SOARING, PERCH_RETURNING };
enum IdleAct    { IDLE_LOOK = 0, IDLE_WALK, IDLE_PECK, IDLE_STRETCH };

struct WildlifePerch {
    float home[3];
    float homeYaw;
    float pos[3];
    float vel[3];
    float yaw, pitch, bank;
    float airspeed;      // Smooth forward aerodynamic speed along nose (eliminates sideways skidding!)
    float yawRate;       // Smoothly filtered turn rate (rad/s) for natural jitter-free banking!
    float flightPitch;   // Smooth aerodynamic flight-path climb/glide angle (rad)
    float foldAmt;       // 1.0 = neatly folded against plump sides, 0.0 = wide open wings!
    float flapPhase;     // Continuous 60 FPS wing phase (zero jumps when changing speed!)
    float wingAngle;     // Smooth instantaneous rigid shoulder hinge angle (rad)
    float stateTimer;
    float actTimer;      // Duration remaining in current idle act (LOOK / WALK / PECK / STRETCH)
    float hopTimer;      // Current hop progress (<0 = airborne hop, >0 = pause between hops)
    float hopStart[3], hopEnd[3];
    float scareDelay;
    float fleeTurn;
    float orbitAng, orbitRad, orbitH;
    float phase;
    float scale;
    float colorP[3], colorA[3];
    float landingDip;    // Smooth 0..1 leg-absorption crouch right after touching down
    float dustCooldown;  // Prevents overlapping wing-wash dust bursts
    int variant;         // 0=Scarlet Macaw, 1=Blue&Gold Macaw, 2=Sunny Canary, 3=Royal Dove, 4=Coastal Seagull
    int state;
    int idleAct;
    int spotKind;        // 0 = Castle facade/pillar/balcony, 1 = Tree crown, 2 = Ground walking/pecking
    bool isBat;
    bool hasGround;
    bool groundSnapped;  // True once live terrain height grid has refined this perch's exact Y
    bool isDynamic;      // Streamed ground/tree bird that relocates seamlessly as Mario explores the whole level!
    bool launchBurstDone;
    bool active;
};

#define MAX_WILDLIFE_DUST 96

struct WildlifeDust {
    float pos[3];
    float vel[3];
    float age, life;
    float startScale, endScale;
    float yaw, pitch, bank;
    float spinY, spinP;
    float col[3];
    bool isFeather;
    bool active;
};

static struct WildlifeDust sWildlifeDust[MAX_WILDLIFE_DUST];
static int sWildlifeDustCursor = 0;

static struct {
    struct WildlifePerch list[MAX_WILDLIFE_PERCHES];
    int count;
    int lastLvl;
    int treeBirdCount;
    int treeBatCount;
    int groundBirdCount;
    float levelTime;
    float soundCooldown;
} sPerches;

static struct VistaInstance sBirdShadows[192];
static struct VistaInstance sBatShadows[64];
static int sNumBirdShadows = 0;
static int sNumBatShadows = 0;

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

// Ground surface filter: grass-only on meadow/castle levels (NEVER dirt/stone paths, bridges or courtyards!)
static bool wildlife_ground_kind_ok(int lvl, uint8_t kind) {
    if (lvl == 1 || lvl == 2 || lvl == 3 || lvl == 5) {
        return kind == GROUND_GRASS;
    }
    if (lvl == 4) {
        // Tall, Tall Mountain uses alpine turf (GROUND_EARTH) and grass, while dirt trails are GROUND_SAND and ledges GROUND_HARD
        return kind == GROUND_GRASS || kind == GROUND_EARTH;
    }
    if (lvl == 6 || lvl == 7) {
        return kind == GROUND_SNOW;
    }
    if (lvl == 9 || lvl == 12) {
        return kind == GROUND_SAND || kind == GROUND_GRASS;
    }
    return kind == GROUND_GRASS;
}

// Queries exact dry flat natural ground height (grass/meadow only on grass levels — never paths or stone!)
static bool wildlife_ground_y(const struct SceneEffects *scene, int lvl, float x, float z, float *outY) {
    const struct SceneParticles *air = &scene->particles;
    int cx = (int) floorf(x / PARTICLE_CELL_SIZE);
    int cz = (int) floorf(z / PARTICLE_CELL_SIZE);
    if (cx < air->first_cell[0] || cz < air->first_cell[1]
        || cx >= air->first_cell[0] + PARTICLE_CELLS || cz >= air->first_cell[1] + PARTICLE_CELLS) {
        return false;
    }
    int row = cz & (PARTICLE_CELLS - 1);
    int col = cx & (PARTICLE_CELLS - 1);
    const struct ParticleCell *cell = &air->cells[row][col];
    if (cell->water > 0.0f || cell->height < -19000.0f || fabsf(cell->slope[0]) + fabsf(cell->slope[1]) > 0.55f) {
        return false;
    }
    if (!wildlife_ground_kind_ok(lvl, air->ground_kind[row][col])) {
        return false;
    }
    *outY = cell->height;
    return true;
}

// Ensures a spawn point has a small grass buffer around it so birds stay cleanly off path borders
static bool wildlife_ground_y_buffered(const struct SceneEffects *scene, int lvl, float x, float z, float *outY) {
    float cy = 0.0f;
    if (!wildlife_ground_y(scene, lvl, x, z, &cy)) {
        return false;
    }
    static const float offs[4][2] = { { 55.0f, 0.0f }, { -55.0f, 0.0f }, { 0.0f, 55.0f }, { 0.0f, -55.0f } };
    for (int k = 0; k < 4; k++) {
        float ny = cy;
        if (!wildlife_ground_y(scene, lvl, x + offs[k][0], z + offs[k][1], &ny) || fabsf(ny - cy) > 55.0f) {
            return false;
        }
    }
    *outY = cy;
    return true;
}

// Checks whether a world XZ coordinate is currently inside the live particle ground grid
static bool wildlife_in_ground_grid(const struct SceneEffects *scene, float x, float z) {
    const struct SceneParticles *air = &scene->particles;
    int cx = (int) floorf(x / PARTICLE_CELL_SIZE);
    int cz = (int) floorf(z / PARTICLE_CELL_SIZE);
    return cx >= air->first_cell[0] && cz >= air->first_cell[1]
           && cx < air->first_cell[0] + PARTICLE_CELLS && cz < air->first_cell[1] + PARTICLE_CELLS;
}

// Queries ANY solid surface height beneath (x, z) — including slopes, ramps, platforms & bridges — for accurate shadows & dust!
static bool wildlife_surface_y(const struct SceneEffects *scene, float x, float z, float *outY) {
    const struct SceneParticles *air = &scene->particles;
    int cx = (int) floorf(x / PARTICLE_CELL_SIZE);
    int cz = (int) floorf(z / PARTICLE_CELL_SIZE);
    if (cx < air->first_cell[0] || cz < air->first_cell[1]
        || cx >= air->first_cell[0] + PARTICLE_CELLS || cz >= air->first_cell[1] + PARTICLE_CELLS) {
        return false;
    }
    const struct ParticleCell *cell = &air->cells[cz & (PARTICLE_CELLS - 1)][cx & (PARTICLE_CELLS - 1)];
    if (cell->height < -19000.0f) {
        return false;
    }
    if (cell->water > 0.0f && cell->water > cell->height + 8.0f) {
        return false;
    }
    *outY = cell->height;
    return true;
}

static void wildlife_spawn_dust_particle(float x, float y, float z, float vx, float vy, float vz,
                                         float s0, float s1, float life,
                                         float r, float g, float b, bool isFeather, uint32_t *sd) {
    struct WildlifeDust *d = &sWildlifeDust[sWildlifeDustCursor];
    sWildlifeDustCursor = (sWildlifeDustCursor + 1) % MAX_WILDLIFE_DUST;
    d->pos[0] = x; d->pos[1] = y; d->pos[2] = z;
    d->vel[0] = vx; d->vel[1] = vy; d->vel[2] = vz;
    d->age = 0.0f;
    d->life = life;
    d->startScale = s0;
    d->endScale = s1;
    d->yaw = wildlife_rand01(sd) * 6.2831853f;
    d->pitch = (wildlife_rand01(sd) - 0.5f) * 1.4f;
    d->bank = (wildlife_rand01(sd) - 0.5f) * 1.4f;
    d->spinY = (wildlife_rand01(sd) - 0.5f) * (isFeather ? 5.2f : 1.6f);
    d->spinP = (wildlife_rand01(sd) - 0.5f) * (isFeather ? 3.8f : 1.1f);
    d->col[0] = r; d->col[1] = g; d->col[2] = b;
    d->isFeather = isFeather;
    d->active = true;
}

// Spawns radial wing-downwash dust/snow/mist puffs (+ fluttering feathers on takeoff!)
static void wildlife_spawn_wing_burst(const struct SceneEffects *scene, int lvl,
                                      float x, float y, float z, float intensity,
                                      const float colP[3], const float colA[3], bool withFeathers, uint32_t sd) {
    float dr = 0.85f, dg = 0.80f, db = 0.68f; // Warm sunlit earth/grass dust
    if (lvl == 6 || lvl == 7 || scene->snow > 0.25f) {
        dr = 0.92f; dg = 0.96f; db = 1.00f;   // Crisp snow powder
    } else if (scene->wetness > 0.35f) {
        dr = 0.78f; dg = 0.86f; db = 0.92f;   // Fine wet mist spray
    } else if (lvl == 9) {
        dr = 0.92f; dg = 0.80f; db = 0.56f;   // Warm desert sand puff
    }

    int count = (intensity > 0.85f) ? 6 : (intensity > 0.55f ? 5 : 3);
    for (int k = 0; k < count; k++) {
        float ang = ((float) k / (float) count) * 6.2831853f + (wildlife_rand01(&sd) - 0.5f) * 0.55f;
        float rad = 10.0f + 16.0f * wildlife_rand01(&sd);
        float spd = (48.0f + 68.0f * wildlife_rand01(&sd)) * intensity;
        float vy  = (18.0f + 34.0f * wildlife_rand01(&sd)) * intensity;
        float s0  = (8.0f + 5.0f * wildlife_rand01(&sd)) * (0.75f + 0.25f * intensity);
        float s1  = (26.0f + 16.0f * wildlife_rand01(&sd)) * (0.75f + 0.25f * intensity);
        float life = 0.48f + 0.32f * wildlife_rand01(&sd);
        float shade = 0.90f + 0.14f * wildlife_rand01(&sd);
        wildlife_spawn_dust_particle(x + cosf(ang) * rad, y + 6.0f + 6.0f * wildlife_rand01(&sd), z + sinf(ang) * rad,
                                     cosf(ang) * spd, vy, sinf(ang) * spd,
                                     s0, s1, life, dr * shade, dg * shade, db * shade, false, &sd);
    }

    if (withFeathers) {
        for (int f = 0; f < 2; f++) {
            float ang = wildlife_rand01(&sd) * 6.2831853f;
            float spd = 35.0f + 45.0f * wildlife_rand01(&sd);
            const float *fc = (f == 0) ? colP : colA;
            wildlife_spawn_dust_particle(x + cosf(ang) * 14.0f, y + 26.0f + 16.0f * wildlife_rand01(&sd), z + sinf(ang) * 14.0f,
                                         cosf(ang) * spd, 52.0f + 36.0f * wildlife_rand01(&sd), sinf(ang) * spd,
                                         14.0f, 12.0f, 1.35f + 0.60f * wildlife_rand01(&sd),
                                         fc[0], fc[1], fc[2], true, &sd);
        }
    }
}

// Odyssey-inspired bird color & shader variant per biome!
static int wildlife_biome_palette(int lvl, int idx, float pr[3], float ac[3]) {
    if (lvl == 4 || lvl == 5 || lvl == 12) {
        // Coastal levels (TTM, THI, JRB): mix of Iconic Odyssey Scarlet Macaws (photo!) & crisp Coastal Seagulls!
        if ((idx % 3) == 0) {
            pr[0] = 0.96f; pr[1] = 0.24f; pr[2] = 0.16f;
            ac[0] = 0.14f; ac[1] = 0.60f; ac[2] = 0.98f;
            return 0; // Odyssey Scarlet Macaw
        }
        pr[0] = 0.96f; pr[1] = 0.97f; pr[2] = 0.98f;
        ac[0] = 0.22f; ac[1] = 0.26f; ac[2] = 0.34f;
        return 4; // Coastal Seagull
    }
    if (lvl == 6 || lvl == 7) {
        // Snow levels (CCM, SL): Snowy Dove, Bluebird & Scarlet Robin!
        int k = idx % 3;
        if (k == 0) {
            pr[0] = 0.96f; pr[1] = 0.97f; pr[2] = 1.00f; ac[0] = 0.38f; ac[1] = 0.56f; ac[2] = 0.84f; return 3;
        }
        if (k == 1) {
            pr[0] = 0.16f; pr[1] = 0.60f; pr[2] = 0.96f; ac[0] = 0.10f; ac[1] = 0.30f; ac[2] = 0.72f; return 1;
        }
        pr[0] = 0.95f; pr[1] = 0.24f; pr[2] = 0.18f; ac[0] = 0.14f; ac[1] = 0.60f; ac[2] = 0.98f; return 0;
    }
    if (lvl == 9) {
        // Desert (SSL): Odyssey Sunny Canary & Scarlet/Blue Oasis Macaws!
        int k = idx % 3;
        if (k == 0) {
            pr[0] = 0.99f; pr[1] = 0.80f; pr[2] = 0.14f; ac[0] = 0.94f; ac[1] = 0.30f; ac[2] = 0.18f; return 2;
        }
        if (k == 1) {
            pr[0] = 0.96f; pr[1] = 0.25f; pr[2] = 0.16f; ac[0] = 0.14f; ac[1] = 0.60f; ac[2] = 0.98f; return 0;
        }
        pr[0] = 0.14f; pr[1] = 0.62f; pr[2] = 0.94f; ac[0] = 0.98f; ac[1] = 0.82f; ac[2] = 0.18f; return 1;
    }
    // Castle Grounds, BOB, WF: Iconic Super Mario Odyssey Scarlet Macaws (featured!), Blue&Gold Macaws, Sunny Canaries & Royal White Doves!
    static const int order[6] = { 0, 0, 1, 2, 0, 3 };
    int v = order[idx % 6];
    if (v == 0) {
        pr[0] = 0.96f; pr[1] = 0.24f; pr[2] = 0.16f; ac[0] = 0.14f; ac[1] = 0.60f; ac[2] = 0.98f;
    } else if (v == 1) {
        pr[0] = 0.14f; pr[1] = 0.58f; pr[2] = 0.96f; ac[0] = 0.10f; ac[1] = 0.28f; ac[2] = 0.72f;
    } else if (v == 2) {
        pr[0] = 0.99f; pr[1] = 0.80f; pr[2] = 0.14f; ac[0] = 0.94f; ac[1] = 0.28f; ac[2] = 0.18f;
    } else {
        pr[0] = 0.97f; pr[1] = 0.96f; pr[2] = 0.95f; ac[0] = 0.42f; ac[1] = 0.54f; ac[2] = 0.74f;
    }
    return v;
}

static void wildlife_init_perch(struct WildlifePerch *p, float x, float y, float z, float yaw, float scale,
                                int spotKind, bool isBat, bool hasGround, bool isDynamic, int variant,
                                float pr, float pg, float pb, float ar, float ag, float ab, uint32_t seed) {
    memset(p, 0, sizeof(*p));
    p->home[0] = p->pos[0] = p->hopStart[0] = p->hopEnd[0] = x;
    p->home[1] = p->pos[1] = p->hopStart[1] = p->hopEnd[1] = y;
    p->home[2] = p->pos[2] = p->hopStart[2] = p->hopEnd[2] = z;
    p->homeYaw = p->yaw = yaw;
    p->foldAmt = 1.0f;
    p->phase = wildlife_rand01(&seed) * 6.2831853f;
    p->flapPhase = p->phase;
    p->actTimer = 1.0f + 2.5f * wildlife_rand01(&seed);
    p->hopTimer = 0.4f + 1.0f * wildlife_rand01(&seed);
    p->idleAct = (spotKind == 2) ? ((int) (wildlife_rand01(&seed) * 3.0f)) : IDLE_LOOK;
    p->fleeTurn = (wildlife_rand01(&seed) > 0.5f ? 1.0f : -1.0f) * (0.34f + 0.24f * wildlife_rand01(&seed));
    p->orbitRad = 950.0f + 480.0f * wildlife_rand01(&seed);
    p->orbitH   = 640.0f + 320.0f * wildlife_rand01(&seed);
    p->scale = scale;
    p->variant = variant;
    p->colorP[0] = pr; p->colorP[1] = pg; p->colorP[2] = pb;
    p->colorA[0] = ar; p->colorA[1] = ag; p->colorA[2] = ab;
    p->state = PERCH_IDLE;
    p->spotKind = spotKind;
    p->isBat = isBat;
    p->hasGround = hasGround;
    p->groundSnapped = isDynamic;
    p->isDynamic = isDynamic;
    p->active = true;
}

static void wildlife_add_perch(float x, float y, float z, float yaw, float scale, int spotKind,
                               bool isBat, bool hasGround, bool isDynamic, int variant,
                               float pr, float pg, float pb, float ar, float ag, float ab, uint32_t seed) {
    if (sPerches.count >= MAX_WILDLIFE_PERCHES) {
        return;
    }
    wildlife_init_perch(&sPerches.list[sPerches.count++], x, y, z, yaw, scale, spotKind, isBat, hasGround,
                        isDynamic, variant, pr, pg, pb, ar, ag, ab, seed);
}

static void wildlife_add_curated_spots(const struct SceneEffects *scene, int lvl, const float (*spots)[3], int count,
                                       float baseScale, uint32_t seedBase) {
    for (int k = 0; k < count; k++) {
        uint32_t sd = seedBase + (uint32_t) k * 67u;
        float pr[3], ac[3];
        int v = wildlife_biome_palette(lvl, k, pr, ac);
        float gx = spots[k][0], gy = spots[k][1], gz = spots[k][2];
        bool snapped = false;
        if (wildlife_in_ground_grid(scene, gx, gz)) {
            if (wildlife_ground_y(scene, lvl, gx, gz, &gy) && fabsf(gy - spots[k][1]) < 220.0f) {
                snapped = true;
            } else {
                // Skip any curated spot that lands on a path, bridge or stone surface!
                continue;
            }
        }
        wildlife_add_perch(gx, snapped ? gy : spots[k][1], gz,
                           wildlife_rand01(&sd) * 6.283f, baseScale + 4.0f * (float) (k & 1),
                           2, false, true, false, v,
                           pr[0], pr[1], pr[2], ac[0], ac[1], ac[2], sd);
        if (sPerches.count > 0) {
            sPerches.list[sPerches.count - 1].groundSnapped = snapped;
        }
    }
}

static void wildlife_init_level_perches(const struct SceneEffects *scene, int lvl, int areaKey) {
    sPerches.count = 0;
    sPerches.lastLvl = areaKey;
    sPerches.treeBirdCount = 0;
    sPerches.treeBatCount = 0;
    sPerches.groundBirdCount = 0;
    sPerches.levelTime = 0.0f;
    memset(sWildlifeDust, 0, sizeof(sWildlifeDust));
    sWildlifeDustCursor = 0;

    if (lvl == 1) {
        // === CASTLE GROUNDS: REAL CASTLE ROOFTOPS, TREES & GREEN LAWNS ONLY (ZERO PATHS/BRIDGE/COURTYARD!) ===
        static const float castleFacade[4][4] = {
            { -1540.0f, 3174.0f, -4410.0f,  0.45f }, // Castle upper roof (west flat terrace)
            {  1240.0f, 3174.0f, -3890.0f, -0.30f }, // Castle upper roof (front-east flat terrace)
            {  -920.0f, 3174.0f, -5280.0f,  0.25f }, // Castle upper roof (central-west near Yoshi)
            {  1540.0f, 3174.0f, -4750.0f, -0.55f }, // Castle upper roof (east flat terrace)
        };
        for (int k = 0; k < 4; k++) {
            uint32_t sd = 1001u + (uint32_t) k * 37u;
            float pr[3], ac[3];
            int v = wildlife_biome_palette(1, k, pr, ac);
            wildlife_add_perch(castleFacade[k][0], castleFacade[k][1], castleFacade[k][2], castleFacade[k][3],
                               54.0f, 0, false, true, false, v,
                               pr[0], pr[1], pr[2], ac[0], ac[1], ac[2], sd);
            sPerches.list[sPerches.count - 1].groundSnapped = true;
        }

        static const float castleGround[16][3] = {
            { -1620.0f, 260.0f,  4080.0f }, // Starting left lawn (pair)
            { -1780.0f, 260.0f,  3940.0f },
            {  -920.0f, 260.0f,  5150.0f }, // South-west starting meadow
            { -1180.0f, 260.0f,  2850.0f }, // Left front meadow
            { -2050.0f, 260.0f,  2100.0f }, // Left flower garden (pair)
            { -2210.0f, 260.0f,  2220.0f },
            { -1020.0f, 260.0f,  1260.0f }, // Left moatside lawn
            {   420.0f, 260.0f,  2080.0f }, // Right flower garden (pair)
            {   580.0f, 260.0f,  2190.0f },
            {  1480.0f, 260.0f,  1660.0f }, // East lawn
            {  1250.0f, 260.0f,  3120.0f }, // South-east green meadow
            { -4850.0f, 260.0f,  1380.0f }, // West garden meadow
            {  5900.0f, 260.0f, -2050.0f }, // East Castle garden
            { -3150.0f, 260.0f,   450.0f }, // Far west lakeside grass
            {  2850.0f, 260.0f,   650.0f }, // Far east cannon-side meadow
            {  4350.0f, 380.0f,  -450.0f }, // East hill meadow
        };
        wildlife_add_curated_spots(scene, 1, castleGround, 16, 48.0f, 2001u);
    } else if (lvl == 2) {
        // === LEVEL 1 (BOB-OMB BATTLEFIELD): GREEN PASTURES, MEADOWS & FLOWER VALLEYS ONLY ===
        static const float bobPastures[22][3] = {
            { -3550.0f,    0.0f,  6250.0f }, // Starting green field (pair)
            { -3400.0f,    0.0f,  6150.0f },
            { -2150.0f,  152.0f,  5450.0f }, // Bridge approach grass
            {  1700.0f,  768.0f,  4350.0f }, // East grass plateau
            {  3200.0f,  768.0f,  5750.0f }, // Lower-east Goomba pasture (pair)
            {  3360.0f,  768.0f,  5620.0f },
            {  1020.0f,  768.0f,  2850.0f }, // Chain Chomp meadow (east)
            {  -520.0f,  768.0f,  2450.0f }, // Chain Chomp meadow (west)
            { -5880.0f,  768.0f,  2150.0f }, // Red-coin wooden-post pasture (pair)
            { -5720.0f,  768.0f,  2260.0f },
            { -6250.0f,  768.0f,  1520.0f }, // West pasture corner
            { -6480.0f, 1024.0f, -1450.0f }, // Far-west cliff meadow
            { -4550.0f, 1024.0f, -1250.0f }, // West hill terrace
            { -2350.0f,    0.0f,  1250.0f }, // Central green valley (south)
            { -1650.0f,    0.0f,  -650.0f }, // Central green valley (north)
            { -2650.0f,    0.0f, -3450.0f }, // Flower pasture behind gate (pair)
            { -2490.0f,    0.0f, -3340.0f },
            {  5350.0f,  877.0f,  1850.0f }, // East lower green field
            {  4950.0f, 1352.0f,   720.0f }, // East hillside terrace
            {  2700.0f, 1571.0f, -1500.0f }, // Lower mountain slope grass
            {  6550.0f, 2041.0f, -6350.0f }, // Far-back mountain green terrace
            {  4580.0f, 3072.0f,  1650.0f }, // Floating sky island meadow
        };
        wildlife_add_curated_spots(scene, 2, bobPastures, 22, 50.0f, 3001u);
    } else if (lvl == 3) {
        // === LEVEL 2 (WHOMP'S FORTRESS): GRASSY MEADOWS & FLOWER TERRACES ONLY (ZERO STONE COURTYARDS/RAMPS!) ===
        static const float wfSpots[8][3] = {
            {  3950.0f,  256.0f,  4850.0f }, // Starting green meadow (pair)
            {  3810.0f,  256.0f,  4740.0f },
            {  3500.0f,  960.0f,  2600.0f }, // Lower grass terrace
            { -2680.0f,  386.0f,  -180.0f }, // Poolside lower grass (pair)
            { -2540.0f,  386.0f,   -60.0f },
            { -2620.0f, 2560.0f,   120.0f }, // West upper flower grass
            { -2380.0f, 2560.0f,  -750.0f }, // West upper terrace grass
            {  3250.0f, 2304.0f,   -60.0f }, // East grass ledge
        };
        wildlife_add_curated_spots(scene, 3, wfSpots, 8, 50.0f, 4001u);
    } else if (lvl == 4) {
        // === TALL, TALL MOUNTAIN: STARTING MEADOW, CLIFF LEDGES, MOLE TERRACES & SUMMIT! ===
        static const float ttmSpots[12][3] = {
            {   820.0f, -4331.0f,  5250.0f }, // Starting green meadow (pair)
            {   970.0f, -4331.0f,  5140.0f },
            {  1550.0f, -4236.0f,  5100.0f }, // East starting grass
            {  4350.0f, -4607.0f,  1150.0f }, // Lower eastern cliff meadow
            {  4850.0f, -3994.0f, -3300.0f }, // Cannon cliff grass
            { -1180.0f, -3448.0f, -4250.0f }, // Back valley green terrace
            {   950.0f, -2668.0f,  3150.0f }, // Mid-lower ledge near buddy
            { -3350.0f, -2480.0f,  -950.0f }, // West Bob-omb grass trail
            { -3420.0f, -2409.0f,    80.0f }, // West switchback
            { -2150.0f, -2559.0f, -2350.0f }, // Lower Monty Mole meadow
            { -2250.0f, -1023.0f, -2150.0f }, // Upper Monty Mole meadow
            {  3450.0f, -1304.0f,  1320.0f }, // Waterfall cliff ledge
        };
        wildlife_add_curated_spots(scene, 4, ttmSpots, 12, 50.0f, 5001u);
    } else if (lvl == 5) {
        // === TINY-HUGE ISLAND: BOTH HUGE ISLAND (ALL MEADOWS) & TINY ISLAND (COMPACT HILLS)! ===
        if (scene->vista_sea_y < -2000.0f) {
            static const float thiHugeSpots[14][3] = {
                { -1050.0f, -2559.0f,  6450.0f }, // Starting south peninsula (pair)
                {  -890.0f, -2559.0f,  6340.0f },
                {  6450.0f, -2559.0f,  1750.0f }, // East shoreline meadow
                {  6450.0f, -2832.0f,  6750.0f }, // South-east cannon meadow
                {  -750.0f, -2236.0f,  2950.0f }, // Koopa green hill
                { -2850.0f,  -511.0f,  2350.0f }, // West butterfly meadow (pair)
                { -2680.0f,  -511.0f,  2240.0f },
                {  4620.0f,  -533.0f,  2180.0f }, // East butterfly meadow (pair)
                {  4780.0f,  -533.0f,  2080.0f },
                {   820.0f,  -502.0f,  2650.0f }, // Central green terrace
                {  5450.0f, -1677.0f, -2850.0f }, // North-east slope
                { -4750.0f,  -395.0f, -1350.0f }, // North-west green cliff
                {   -60.0f, -1637.0f, -4850.0f }, // Far-north beach meadow
                {   180.0f,  2233.0f,   380.0f }, // Island summit grass
            };
            wildlife_add_curated_spots(scene, 5, thiHugeSpots, 14, 52.0f, 6001u);
        } else {
            static const float thiTinySpots[6][3] = {
                { -1550.0f,  -890.0f,  1650.0f },
                {   250.0f,  -150.0f,   820.0f },
                {  1450.0f,  -160.0f,   680.0f },
                {  -860.0f,  -150.0f,   720.0f },
                {  1650.0f,  -500.0f,  -850.0f },
                {    40.0f,   666.0f,   120.0f },
            };
            wildlife_add_curated_spots(scene, 5, thiTinySpots, 6, 36.0f, 6501u);
        }
    } else if (lvl == 6) {
        // === COOL, COOL MOUNTAIN: SUMMIT, CABIN YARD, SNOWY LEDGES & LOWER PENGUIN VALLEY ===
        static const float ccmSpots[10][3] = {
            { -2250.0f,  2912.0f,  -780.0f }, // Summit cabin yard (pair)
            { -2090.0f,  2912.0f,  -680.0f },
            {  2350.0f,  2622.0f, -1650.0f }, // East summit snowfield
            { -5850.0f, -1740.0f,  1850.0f }, // West mid-mountain ledge
            { -4850.0f, -1740.0f,  4450.0f }, // Cannon snow ledge
            {  4180.0f, -3068.0f,   350.0f }, // East mid-mountain snowfield
            { -1120.0f, -3583.0f,  5750.0f }, // Lower buddy snow terrace
            { -3480.0f, -4607.0f,  4650.0f }, // Lower village snowfield
            { -4920.0f, -4659.0f, -1120.0f }, // Mother penguin snowy plain
            { -4900.0f, -4740.0f, -2550.0f }, // Far north snowy plain
        };
        wildlife_add_curated_spots(scene, 6, ccmSpots, 10, 48.0f, 7001u);
    } else if (lvl == 7) {
        // === SNOWMAN'S LAND: FROZEN PLAINS, SIGNPOST HILL, NORTH & WEST SNOWFIELDS ===
        static const float slSpots[10][3] = {
            {   520.0f,  1060.0f,  5650.0f }, // Starting snow plain (pair)
            {   680.0f,  1060.0f,  5520.0f },
            {  1280.0f,  1080.0f,  3950.0f }, // Central snowfield
            {  3950.0f,  1024.0f,   480.0f }, // East signpost hill
            {  4520.0f,  1061.0f, -5080.0f }, // North-east snowfield
            {   520.0f,  1050.0f, -4420.0f }, // North snow plain
            { -4050.0f,  1092.0f, -4580.0f }, // North-west plain
            { -3620.0f,  1120.0f,  1150.0f }, // West snowfield
            { -6120.0f,  1390.0f,  4620.0f }, // South-west terrace
            { -6450.0f,  2040.0f, -4920.0f }, // Upper ice ridge
        };
        wildlife_add_curated_spots(scene, 7, slSpots, 10, 48.0f, 8001u);
    } else if (lvl == 9) {
        // === SHIFTING SAND LAND: OASIS SHORES, PYRAMID PLAZA, DUNES & SANDSTONE TERRACES ===
        static const float sslSpots[10][3] = {
            {  5850.0f,    51.0f,  2950.0f }, // Oasis shore (pair)
            {  5690.0f,    51.0f,  3100.0f },
            {  5450.0f,    51.0f,  3550.0f }, // South-east palm grove
            {  4720.0f,    40.0f,  4480.0f }, // Starting dune edge
            {  5020.0f,    26.0f,  -280.0f }, // East oasis path
            {  6580.0f,     0.0f, -6550.0f }, // Far north-east cannon dunes
            { -3150.0f,   256.0f,   720.0f }, // West pyramid courtyard
            { -5220.0f,    64.0f,  2950.0f }, // South-west desert plain
            { -5780.0f,   200.0f,  -820.0f }, // West sandstone ridge
            { -2180.0f,   787.0f, -2080.0f }, // Pyramid upper terrace
        };
        wildlife_add_curated_spots(scene, 9, sslSpots, 10, 48.0f, 9001u);
    } else if (lvl == 12) {
        // === JOLLY ROGER BAY: SUNNY BEACHES, HARBOR CLIFFS & COASTAL ROCKS ===
        static const float jrbSpots[8][3] = {
            { -6150.0f,  1126.0f,  1650.0f }, // Starting coastal cliff (pair)
            { -5990.0f,  1126.0f,  1560.0f },
            { -2450.0f,  1331.0f,  6450.0f }, // South cliff terrace
            { -2380.0f,  2110.0f,  5980.0f }, // High overlook ledge
            {  -520.0f,   530.0f,  5820.0f }, // Mid coastal rock
            {  4750.0f,  1800.0f,  4580.0f }, // East cliff pillar
            {  4350.0f,  2200.0f,  1350.0f }, // Far east rock plateau
            {  5320.0f,  2200.0f,  1350.0f }, // Far east cliff edge
        };
        wildlife_add_curated_spots(scene, 12, jrbSpots, 8, 50.0f, 10001u);
    }
}

// Streams & recycles extra lively walking/pecking ground birds seamlessly around Mario across the ENTIRE level!
static void wildlife_discover_ground_birds(const struct SceneEffects *scene, int lvl) {
    if (lvl == 10 || lvl == 11 || lvl == 8) {
        return;
    }
    const int targetDyn = (lvl == 1 || lvl == 2) ? 10 : 12;
    const bool initialLoad = (sPerches.levelTime < 1.2f);
    const int curCap = initialLoad ? 4 : targetDyn;

    const float px = scene->player[0];
    const float py = scene->player[1];
    const float pz = scene->player[2];
    const float cx = scene->camera[0];
    const float cz = scene->camera[2];

    // Find a far-behind idle dynamic bird slot we can seamlessly relocate ahead as Mario explores the map!
    int recycleIdx = -1;
    if (sPerches.groundBirdCount >= curCap && !initialLoad) {
        float worstD2 = 1950.0f * 1950.0f;
        for (int p = 0; p < sPerches.count; p++) {
            const struct WildlifePerch *wp = &sPerches.list[p];
            if (!wp->active || !wp->isDynamic || wp->isBat || wp->spotKind != 2 || wp->state != PERCH_IDLE) {
                continue;
            }
            float pdx = wp->home[0] - px, pdz = wp->home[2] - pz;
            float pd2 = pdx * pdx + pdz * pdz;
            float cdx = wp->home[0] - cx, cdz = wp->home[2] - cz;
            float cd2 = cdx * cdx + cdz * cdz;
            if (pd2 > worstD2 && cd2 > 1650.0f * 1650.0f) {
                worstD2 = pd2;
                recycleIdx = p;
            }
        }
        if (recycleIdx < 0) {
            return;
        }
    }

    const float minR = initialLoad ? 450.0f : 880.0f;
    const float maxR = 1650.0f;
    // True world-space camera forward vector in XZ (matches gfx_bgfx_scene.h az = { axes[2][0], axes[2][1], -axes[2][2] }!)
    const float camFwdX = scene->axes[2][0];
    const float camFwdZ = -scene->axes[2][2];
    const float camFwdLen = sqrtf(camFwdX * camFwdX + camFwdZ * camFwdZ);
    const float lookAng = (camFwdLen > 0.05f) ? atan2f(camFwdZ, camFwdX) : 0.0f;

    uint32_t sd = (uint32_t) (lvl * 977) ^ ((uint32_t) sPerches.groundBirdCount * 2654435761u) ^ (uint32_t) (sPerches.levelTime * 60.0f);
    int spawnedThisFrame = 0;
    for (int tries = 0; tries < 24 && spawnedThisFrame < 2; tries++) {
        if (recycleIdx < 0 && (sPerches.groundBirdCount >= curCap || sPerches.count >= MAX_WILDLIFE_PERCHES)) {
            break;
        }
        // Bias sampling gently toward the direction Mario is exploring so fresh zones ahead populate immediately!
        float ang = (tries < 14 && !initialLoad)
            ? (lookAng + (wildlife_rand01(&sd) - 0.5f) * 2.6f)
            : (wildlife_rand01(&sd) * 6.2831853f);
        float rad = minR + (maxR - minR) * wildlife_rand01(&sd);
        float gx = px + cosf(ang) * rad;
        float gz = pz + sinf(ang) * rad;
        float gy = 0.0f;
        if (!wildlife_ground_y_buffered(scene, lvl, gx, gz, &gy) || fabsf(gy - py) > 850.0f) {
            continue;
        }
        bool tooClose = false;
        for (int p = 0; p < sPerches.count; p++) {
            if (p == recycleIdx || sPerches.list[p].spotKind != 2) continue;
            float dx = gx - sPerches.list[p].home[0];
            float dz = gz - sPerches.list[p].home[2];
            if (dx * dx + dz * dz < 480.0f * 480.0f) {
                tooClose = true;
                break;
            }
        }
        if (tooClose) {
            continue;
        }
        float pr[3], ac[3];
        int palIdx = (recycleIdx >= 0) ? (recycleIdx + (int) (sPerches.levelTime * 3.0f)) : sPerches.groundBirdCount;
        int v = wildlife_biome_palette(lvl, palIdx, pr, ac);
        float sc = 50.0f + 4.0f * (float) (palIdx & 1);

        if (recycleIdx >= 0) {
            wildlife_init_perch(&sPerches.list[recycleIdx], gx, gy, gz, wildlife_rand01(&sd) * 6.283f, sc,
                                2, false, true, true, v, pr[0], pr[1], pr[2], ac[0], ac[1], ac[2], sd);
            recycleIdx = -1;
            spawnedThisFrame++;
            break;
        } else {
            wildlife_add_perch(gx, gy, gz, wildlife_rand01(&sd) * 6.283f, sc, 2, false, true, true, v,
                               pr[0], pr[1], pr[2], ac[0], ac[1], ac[2], sd);
            sPerches.groundBirdCount++;
            spawnedThisFrame++;

            if (sPerches.groundBirdCount < curCap && sPerches.count < MAX_WILDLIFE_PERCHES && (sPerches.groundBirdCount & 1) == 1) {
                float bang = wildlife_rand01(&sd) * 6.2831853f;
                float bx = gx + cosf(bang) * 130.0f;
                float bz = gz + sinf(bang) * 130.0f;
                float by = gy;
                if (wildlife_ground_y_buffered(scene, lvl, bx, bz, &by) && fabsf(by - gy) < 40.0f) {
                    int v2 = wildlife_biome_palette(lvl, sPerches.groundBirdCount, pr, ac);
                    wildlife_add_perch(bx, by, bz, wildlife_rand01(&sd) * 6.283f, sc * 0.96f, 2, false, true, true, v2,
                                       pr[0], pr[1], pr[2], ac[0], ac[1], ac[2], sd ^ 0x3C3Cu);
                    sPerches.groundBirdCount++;
                }
            }
        }
    }
}

static void wildlife_register_trees(const struct SceneEffects *scene, int lvl) {
    const bool isHaunted = (lvl == 10 || lvl == 11);
    const bool isSnow    = (lvl == 6 || lvl == 7);

    const int maxTreeBirds = isHaunted ? 0 : (lvl == 1 ? 12 : 10);
    const int maxTreeBats  = isSnow ? 0 : (isHaunted ? 8 : 5);

    const float px = scene->player[0];
    const float pz = scene->player[2];
    const float cx = scene->camera[0];
    const float cz = scene->camera[2];

    for (int i = 0; i < scene->num_trees; i++) {
        const struct SceneTree *tr = &scene->trees[i];
        if (tr->kind == TREE_KIND_NONE || tr->scale < 0.45f) {
            continue;
        }
        float pdx = tr->position[0] - px;
        float pdz = tr->position[2] - pz;
        float treePlayerD2 = pdx * pdx + pdz * pdz;
        if (sPerches.levelTime > 1.2f) {
            float cdx = tr->position[0] - cx;
            float cdz = tr->position[2] - cz;
            if (cdx * cdx + cdz * cdz < 1200.0f * 1200.0f) {
                continue;
            }
        }
        bool tooClose = false;
        for (int p = 0; p < sPerches.count; p++) {
            if (sPerches.list[p].spotKind != 1) continue;
            float dx = tr->position[0] - sPerches.list[p].home[0];
            float dz = tr->position[2] - sPerches.list[p].home[2];
            if (dx * dx + dz * dz < 880.0f * 880.0f) {
                tooClose = true;
                break;
            }
        }
        if (tooClose) {
            continue;
        }

        // Check if we can add a new tree bird/bat OR recycle a far-away idle tree bird onto this closer tree!
        int recycleBird = -1;
        if (sPerches.treeBirdCount >= maxTreeBirds && !isHaunted && treePlayerD2 < 2400.0f * 2400.0f) {
            float worstD2 = 3200.0f * 3200.0f;
            for (int p = 0; p < sPerches.count; p++) {
                const struct WildlifePerch *wp = &sPerches.list[p];
                if (!wp->active || !wp->isDynamic || wp->isBat || wp->spotKind != 1 || wp->state != PERCH_IDLE) {
                    continue;
                }
                float wdx = wp->home[0] - px, wdz = wp->home[2] - pz;
                float wd2 = wdx * wdx + wdz * wdz;
                float wcx = wp->home[0] - cx, wcz = wp->home[2] - cz;
                if (wd2 > worstD2 && wcx * wcx + wcz * wcz > 2400.0f * 2400.0f) {
                    worstD2 = wd2;
                    recycleBird = p;
                }
            }
        }

        bool wantBird = (sPerches.treeBirdCount < maxTreeBirds && sPerches.count < MAX_WILDLIFE_PERCHES) || (recycleBird >= 0);
        bool wantBat  = (!wantBird && sPerches.treeBatCount < maxTreeBats && sPerches.count < MAX_WILDLIFE_PERCHES);
        if (!wantBird && !wantBat) {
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

        if (wantBird) {
            float pr[3], ac[3];
            int pal = (recycleBird >= 0) ? recycleBird : sPerches.treeBirdCount;
            int v = wildlife_biome_palette(lvl, pal, pr, ac);
            if (recycleBird >= 0) {
                wildlife_init_perch(&sPerches.list[recycleBird],
                                    tr->position[0] + cosf(ang) * offR, tr->position[1] + topY,
                                    tr->position[2] + sinf(ang) * offR, ang, 52.0f, 1, false, true, true, v,
                                    pr[0], pr[1], pr[2], ac[0], ac[1], ac[2], sd);
            } else {
                wildlife_add_perch(tr->position[0] + cosf(ang) * offR, tr->position[1] + topY,
                                   tr->position[2] + sinf(ang) * offR, ang, 52.0f, 1, false, true, true, v,
                                   pr[0], pr[1], pr[2], ac[0], ac[1], ac[2], sd);
                sPerches.treeBirdCount++;
            }
        } else if (wantBat) {
            float batR = (tr->kind == TREE_KIND_BROADLEAF) ? (116.0f * tr->scale) : (62.0f * tr->scale);
            float batY = (tr->kind == TREE_KIND_BROADLEAF) ? (335.0f * tr->scale) : (310.0f * tr->scale);
            wildlife_add_perch(tr->position[0] + cosf(ang) * batR, tr->position[1] + batY,
                               tr->position[2] + sinf(ang) * batR, ang,
                               42.0f, 1, true, true, true, 0,
                               0.11f, 0.10f, 0.14f, 0.17f, 0.13f, 0.21f, sd ^ 0x55AAu);
            sPerches.treeBatCount++;
        }
    }
}

static void wildlife_start_takeoff(struct WildlifePerch *p, const float player[3], bool triggerSound) {
    if (p->state == PERCH_TAKEOFF || p->state == PERCH_SOARING) {
        return;
    }
    bool wasAirborne = (p->state == PERCH_RETURNING);
    p->state = PERCH_TAKEOFF;
    p->scareDelay = 0.0f;
    float dx = p->pos[0] - player[0];
    float dz = p->pos[2] - player[2];
    float len = sqrtf(dx * dx + dz * dz);
    float awayAng = (len > 10.0f) ? atan2f(dx, dz) : p->yaw;
    awayAng = wildlife_angle_wrap(awayAng + p->fleeTurn * 0.45f);
    p->orbitAng = awayAng;
    p->dustCooldown = 0.0f;

    if (wasAirborne) {
        // Already flying (aborted landing): pull smoothly into climb without freezing or crouching mid-air!
        p->stateTimer = 0.14f;
        p->launchBurstDone = true;
        p->airspeed = fmaxf(p->airspeed, 260.0f);
        p->flightPitch = fmaxf(p->flightPitch, 0.12f);
    } else {
        // Start ON THE GROUND (zero instant levitation!): brief leg-coil crouch + wings raised high overhead,
        // then smooth aerodynamic spring-launch on the first strong downstroke!
        p->stateTimer = 0.0f;
        p->vel[0] = 0.0f;
        p->vel[1] = 0.0f;
        p->vel[2] = 0.0f;
        p->airspeed = 0.0f;
        p->yawRate = 0.0f;
        p->flightPitch = 0.0f;
        p->launchBurstDone = false;
        p->flapPhase = 1.5707963f; // Wings raised high ready for first powerful downstroke
    }
    if (triggerSound && !p->isBat && sPerches.soundCooldown <= 0.0f) {
        gSceneEffects.bird_scare_sound = true;
        sPerches.soundCooldown = 3.5f;
    }
}

static void draw_wildlife(void) {
    const struct SceneEffects *scene = &gSceneEffects;
    const struct SceneDay *day = &scene->day;
    sNumBirdShadows = 0;
    sNumBatShadows = 0;
    if (!sVista.ready || !scene->valid || scene->underwater || !scene->open_sky) {
        return;
    }
    if (!configTrees && !configHaze && !configClouds && configParticles == 0) {
        return;
    }

    const int lvl = scene->vista_level;
    if (lvl <= 0) {
        return;
    }

    // TRUE 60 FPS (or 120 FPS) smooth frame delta using sTime — ZERO 30 Hz stutter!
    const float t = sTime;
    const float dt = fminf(1.0f / (30.0f * (float) (gFramesPerUpdate > 0 ? gFramesPerUpdate : 1)), 0.05f);
    if (sPerches.soundCooldown > 0.0f) {
        sPerches.soundCooldown = fmaxf(0.0f, sPerches.soundCooldown - dt);
    }

    const int areaKey = lvl * 4 + (lvl == 5 && scene->vista_sea_y > -2000.0f ? 1 : 0);
    if (sPerches.lastLvl != areaKey) {
        wildlife_init_level_perches(scene, lvl, areaKey);
    }
    sPerches.levelTime += dt;
    wildlife_discover_ground_birds(scene, lvl);
    if (scene->num_trees > 0) {
        wildlife_register_trees(scene, lvl);
    }

    const bool isHaunted = (lvl == 10 || lvl == 11);
    const bool isSnowLvl = (lvl == 6 || lvl == 7);
    const float night = isHaunted ? 1.0f : (day->active ? day->night : 0.0f);
    const float storm = configClouds ? fminf(fmaxf(scene->clouds, 0.0f), 1.0f) : 0.0f;
    const float wetness = fminf(fmaxf(scene->wetness, 0.0f), 1.0f);
    const float snows = scene->snow > 0.0f ? 1.0f : 0.0f;
    const float snowFall = (scene->particles.weather == SCENE_WEATHER_SNOW) ? fminf(fmaxf(scene->particles.amount, 0.0f), 1.0f) : 0.0f;
    const float warm = day->active ? (day->own_haze * (1.0f - night)) : 0.0f;

    float badWeather = storm * 1.05f + wetness * 0.85f + snowFall * 1.15f;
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

    struct VistaInstance birds[192], flockBirds[48], bats[64];
    int nBirds = 0, nFlockBirds = 0, nBats = 0;

    // === PART A: INTERACTIVE ODYSSEY GROUND, FACADE & TREE BIRDS + NIGHT BATS ===
    for (int i = 0; i < sPerches.count; i++) {
        struct WildlifePerch *p = &sPerches.list[i];
        if (!p->active) {
            continue;
        }
        const float vis = p->isBat ? batVis : birdVis;

        // Refine curated perch Y & validate grass/natural surface once Mario's ground grid covers it
        if (p->spotKind == 2 && !p->groundSnapped && wildlife_in_ground_grid(scene, p->home[0], p->home[2])) {
            float gy = 0.0f;
            if (wildlife_ground_y(scene, lvl, p->home[0], p->home[2], &gy) && fabsf(gy - p->home[1]) < 220.0f) {
                p->home[1] = gy;
                if (p->state == PERCH_IDLE || p->state == PERCH_ALERT) {
                    p->pos[1] = gy;
                }
                p->groundSnapped = true;
            } else {
                // If a curated spot lands on a dirt/stone path, nudge it onto nearby grass or remove it
                bool moved = false;
                for (int k = 0; k < 8 && !moved; k++) {
                    float a = (float) k * 0.785398f;
                    float nx = p->home[0] + cosf(a) * 140.0f;
                    float nz = p->home[2] + sinf(a) * 140.0f;
                    if (wildlife_ground_y_buffered(scene, lvl, nx, nz, &gy) && fabsf(gy - p->home[1]) < 160.0f) {
                        p->home[0] = p->pos[0] = p->hopStart[0] = p->hopEnd[0] = nx;
                        p->home[1] = p->pos[1] = p->hopStart[1] = p->hopEnd[1] = gy;
                        p->home[2] = p->pos[2] = p->hopStart[2] = p->hopEnd[2] = nz;
                        p->groundSnapped = true;
                        moved = true;
                    }
                }
                if (!moved) {
                    p->active = false;
                    continue;
                }
            }
        }
        if (vis <= 0.02f && (p->state == PERCH_IDLE || p->state == PERCH_ALERT)) {
            continue;
        }

        float mdx = p->pos[0] - scene->player[0];
        float mdy = p->pos[1] - (scene->player[1] + 80.0f);
        float mdz = p->pos[2] - scene->player[2];
        float mDistXZ = sqrtf(mdx * mdx + mdz * mdz);
        float mDist3D = sqrtf(mdx * mdx + mdy * mdy + mdz * mdz);

        if (p->dustCooldown > 0.0f) {
            p->dustCooldown = fmaxf(0.0f, p->dustCooldown - dt);
        }
        if (p->landingDip > 0.0f) {
            p->landingDip = fmaxf(0.0f, p->landingDip - dt * 4.5f);
        }

        float targetPitch = 0.0f;
        float targetFold = 1.0f;
        float targetBank = 0.0f;
        float flapFreq = 0.0f;
        float flapAmp = 0.0f;
        float bodyYOffset = 0.0f;

        if (p->state == PERCH_IDLE || p->state == PERCH_ALERT) {
            // Check 3-stage Mario proximity: Alert (curious/nervous) -> Takeoff (fly away)!
            bool enterTakeoff = (vis < 0.25f);
            bool enterAlert = false;
            if (p->spotKind == 2) {
                if (mDist3D < 320.0f) enterTakeoff = true;
                else if (mDist3D < 580.0f) enterAlert = true;
            } else if (p->spotKind == 0) {
                if (mDist3D < 380.0f) enterTakeoff = true;
                else if (mDist3D < 620.0f) enterAlert = true;
            } else {
                if (mDistXZ < 310.0f && fabsf(mdy) < 680.0f) enterTakeoff = true;
                else if (mDistXZ < 520.0f && fabsf(mdy) < 760.0f) enterAlert = true;
            }

            if (p->scareDelay > 0.0f) {
                p->scareDelay -= dt;
                if (p->scareDelay <= 0.0f) {
                    enterTakeoff = true;
                }
            }

            if (enterTakeoff) {
                wildlife_start_takeoff(p, scene->player, (vis >= 0.25f));
                // Natural flock ripple: startle nearby birds within 400u with a brief 0.10..0.28s stagger
                for (int j = 0; j < sPerches.count; j++) {
                    if (j == i) continue;
                    struct WildlifePerch *q = &sPerches.list[j];
                    if (!q->active || (q->state != PERCH_IDLE && q->state != PERCH_ALERT) || q->isBat != p->isBat || q->scareDelay > 0.0f) {
                        continue;
                    }
                    float nx = q->pos[0] - p->pos[0], ny = q->pos[1] - p->pos[1], nz = q->pos[2] - p->pos[2];
                    if (nx * nx + ny * ny + nz * nz < 400.0f * 400.0f) {
                        q->scareDelay = 0.10f + 0.18f * (float) ((j * 7) % 5) / 4.0f;
                    }
                }
            } else if (enterAlert) {
                // STAGE 1 — ALERT: stop pecking, perk up, look at Mario, ready wings slightly & take nervous little hops!
                p->state = PERCH_ALERT;
                float towardMario = atan2f(-mdx, -mdz);
                float turnDiff = wildlife_angle_wrap(towardMario - p->yaw);
                p->yaw = wildlife_angle_wrap(p->yaw + turnDiff * fminf(1.0f, dt * 6.5f));
                targetPitch = 0.16f;
                targetFold = 0.72f; // Slightly ruffled/ready wings!
                flapFreq = 5.5f;
                flapAmp = 0.14f;
                // Ground bird takes a quick nervous hop slightly away from Mario!
                if (p->spotKind == 2) {
                    p->hopTimer -= dt;
                    if (p->hopTimer <= 0.0f) {
                        if (p->hopTimer > -0.24f) {
                            float uHop = (-p->hopTimer) / 0.24f;
                            p->pos[0] = p->hopStart[0] + (p->hopEnd[0] - p->hopStart[0]) * uHop;
                            p->pos[2] = p->hopStart[2] + (p->hopEnd[2] - p->hopStart[2]) * uHop;
                            float gy = p->home[1];
                            if (wildlife_ground_y(scene, lvl, p->pos[0], p->pos[2], &gy) && fabsf(gy - p->home[1]) < 65.0f) {
                                p->pos[1] = gy + sinf(uHop * 3.14159f) * 26.0f;
                            } else {
                                p->pos[1] = p->home[1] + sinf(uHop * 3.14159f) * 26.0f;
                            }
                            targetFold = 0.55f;
                        } else {
                            p->hopTimer = 0.65f;
                            p->hopStart[0] = p->pos[0]; p->hopStart[1] = p->pos[1]; p->hopStart[2] = p->pos[2];
                            float away = atan2f(mdx, mdz);
                            float nx = p->pos[0] + sinf(away) * 65.0f;
                            float nz = p->pos[2] + cosf(away) * 65.0f;
                            float gy = p->home[1];
                            if (wildlife_ground_y(scene, lvl, nx, nz, &gy) && fabsf(gy - p->home[1]) < 55.0f) {
                                p->hopEnd[0] = nx; p->hopEnd[2] = nz;
                            } else {
                                p->hopEnd[0] = p->pos[0]; p->hopEnd[2] = p->pos[2];
                            }
                        }
                    }
                }
            } else {
                // RELAXED NATURAL IDLE LIFE: smoothly cycles between LOOK, WALK/HOP, PECK & WING STRETCH!
                p->state = PERCH_IDLE;
                p->actTimer -= dt;
                if (p->actTimer <= 0.0f) {
                    uint32_t asd = (uint32_t) (t * 60.0f) ^ ((uint32_t) i * 2654435761u);
                    float r = wildlife_rand01(&asd);
                    if (p->spotKind == 2) {
                        // Ground birds: 40% walking/hopping, 30% pecking, 16% wing-stretch/flutter, 14% looking around!
                        if (r < 0.40f)      { p->idleAct = IDLE_WALK;    p->actTimer = 2.6f + 2.4f * wildlife_rand01(&asd); }
                        else if (r < 0.70f) { p->idleAct = IDLE_PECK;    p->actTimer = 1.6f + 1.4f * wildlife_rand01(&asd); }
                        else if (r < 0.86f) { p->idleAct = IDLE_STRETCH; p->actTimer = 1.3f + 0.7f * wildlife_rand01(&asd); }
                        else                { p->idleAct = IDLE_LOOK;    p->actTimer = 1.8f + 1.8f * wildlife_rand01(&asd); }
                    } else {
                        // Facade/Tree perched birds: 62% looking around, 24% wing-stretch/flutter, 14% preen/peck!
                        if (r < 0.62f)      { p->idleAct = IDLE_LOOK;    p->actTimer = 2.8f + 3.0f * wildlife_rand01(&asd); }
                        else if (r < 0.86f) { p->idleAct = IDLE_STRETCH; p->actTimer = 1.2f + 0.7f * wildlife_rand01(&asd); }
                        else                { p->idleAct = IDLE_PECK;    p->actTimer = 1.4f + 1.0f * wildlife_rand01(&asd); }
                    }
                }

                if (p->idleAct == IDLE_PECK && !p->isBat) {
                    // Cute double-peck downward toward the ground/branch!
                    float w1 = powf(fmaxf(sinf(t * 4.2f + p->phase), 0.0f), 6.0f);
                    float w2 = powf(fmaxf(sinf(t * 4.2f + p->phase - 0.65f), 0.0f), 6.0f);
                    float peck = fminf(1.0f, w1 + w2 * 0.85f);
                    targetPitch = 0.06f - 0.74f * peck;
                    targetFold = 0.96f;
                } else if (p->idleAct == IDLE_STRETCH && !p->isBat) {
                    // Happy wing-opening stretch & playful flutter showing off rainbow Odyssey wings!
                    targetPitch = 0.14f;
                    targetFold = 0.12f; // Spreads wings wide open!
                    flapFreq = 7.8f;
                    flapAmp = 0.42f;
                } else if (p->idleAct == IDLE_WALK && p->spotKind == 2 && !p->isBat) {
                    // Lively bouncy Mario-style bird walking & hopping across the lawn/courtyard!
                    p->hopTimer -= dt;
                    if (p->hopTimer <= 0.0f) {
                        if (p->hopTimer > -0.28f) {
                            float uHop = (-p->hopTimer) / 0.28f;
                            p->pos[0] = p->hopStart[0] + (p->hopEnd[0] - p->hopStart[0]) * uHop;
                            p->pos[2] = p->hopStart[2] + (p->hopEnd[2] - p->hopStart[2]) * uHop;
                            // True parabolic gravity hop arc: 4 * u * (1 - u)
                            float hopArc = 4.0f * uHop * (1.0f - uHop) * 26.0f;
                            float gy = p->home[1];
                            if (wildlife_ground_y(scene, lvl, p->pos[0], p->pos[2], &gy) && fabsf(gy - p->home[1]) < 65.0f) {
                                p->pos[1] = gy + hopArc;
                            } else {
                                p->pos[1] = p->home[1] + hopArc;
                            }
                            // Cute little wing lift for balance mid-hop + forward tilt peaking at takeoff & landing!
                            targetFold = 0.65f;
                            targetPitch = 0.16f * (1.0f - 2.0f * uHop);
                        } else {
                            p->landingDip = 0.42f;
                            uint32_t hsd = (uint32_t) (t * 100.0f) ^ ((uint32_t) i * 2654435761u);
                            p->hopTimer = 0.36f + 0.55f * wildlife_rand01(&hsd);
                            p->hopStart[0] = p->pos[0]; p->hopStart[1] = p->pos[1]; p->hopStart[2] = p->pos[2];
                            float bestX = p->home[0], bestZ = p->home[2];
                            for (int tries = 0; tries < 6; tries++) {
                                float ang = p->yaw + (wildlife_rand01(&hsd) - 0.5f) * 2.4f;
                                float step = 55.0f + 50.0f * wildlife_rand01(&hsd);
                                float nx = p->pos[0] + sinf(ang) * step;
                                float nz = p->pos[2] + cosf(ang) * step;
                                float hx = nx - p->home[0], hz = nz - p->home[2];
                                if (hx * hx + hz * hz > 260.0f * 260.0f) {
                                    float backAng = atan2f(-hx, -hz);
                                    nx = p->pos[0] + sinf(backAng) * step;
                                    nz = p->pos[2] + cosf(backAng) * step;
                                }
                                float testY = p->home[1];
                                if (wildlife_ground_y(scene, lvl, nx, nz, &testY) && fabsf(testY - p->home[1]) < 55.0f) {
                                    bestX = nx; bestZ = nz;
                                    break;
                                }
                            }
                            p->hopEnd[0] = bestX; p->hopEnd[2] = bestZ;
                        }
                    } else {
                        float hdx = p->hopEnd[0] - p->pos[0], hdz = p->hopEnd[2] - p->pos[2];
                        if (hdx * hdx + hdz * hdz > 4.0f) {
                            float wantYaw = atan2f(hdx, hdz);
                            p->yaw = wildlife_angle_wrap(p->yaw + wildlife_angle_wrap(wantYaw - p->yaw) * fminf(1.0f, dt * 8.0f));
                        }
                        float gy = p->home[1];
                        if (wildlife_ground_y(scene, lvl, p->pos[0], p->pos[2], &gy) && fabsf(gy - p->home[1]) < 65.0f) {
                            p->pos[1] = gy;
                        } else {
                            p->pos[1] = p->home[1];
                        }
                        p->hopStart[0] = p->pos[0]; p->hopStart[1] = p->pos[1]; p->hopStart[2] = p->pos[2];
                    }
                } else {
                    // Calm upright resting look-around on ground / roof / tree!
                    targetPitch = 0.05f;
                    targetFold = 1.0f;
                    if (p->spotKind == 2) {
                        float gy = p->home[1];
                        if (wildlife_ground_y(scene, lvl, p->pos[0], p->pos[2], &gy) && fabsf(gy - p->home[1]) < 65.0f) {
                            p->pos[1] = gy;
                        }
                    }
                }
            }
        } else if (p->state == PERCH_TAKEOFF) {
            // STAGE 2A — SMOOTH AERODYNAMIC CROUCH-LAUNCH & NOSE-ALIGNED CLIMB-OUT!
            p->stateTimer += dt;
            const float launchDelay = 0.13f;
            targetFold = 0.0f;

            if (p->stateTimer < launchDelay) {
                float uCrouch = p->stateTimer / launchDelay;
                bodyYOffset = -5.5f * sinf(uCrouch * 3.1415926f);
                float wantYaw = p->orbitAng;
                p->yaw = wildlife_angle_wrap(p->yaw + wildlife_angle_wrap(wantYaw - p->yaw) * fminf(1.0f, dt * 14.0f));
                targetPitch = -0.20f;
                targetBank = 0.0f;
                flapFreq = 0.0f;
                flapAmp = 0.0f;
                p->flapPhase = 1.5707963f; // Wings raised high ready for first clean downstroke
                p->foldAmt += (0.0f - p->foldAmt) * fminf(1.0f, dt * 24.0f);
                p->wingAngle += (1.08f - p->wingAngle) * fminf(1.0f, dt * 22.0f);
            } else {
                float airT = p->stateTimer - launchDelay;
                if (!p->launchBurstDone) {
                    p->launchBurstDone = true;
                    p->airspeed = p->isBat ? 255.0f : 240.0f;
                    p->flightPitch = p->isBat ? 0.42f : 0.50f;
                    p->pitch = p->flightPitch;
                    p->yawRate = p->fleeTurn * 0.40f;
                    if (!p->isBat && p->spotKind != 1) {
                        uint32_t dsd = (uint32_t) (t * 1000.0f) ^ ((uint32_t) i * 2654435761u);
                        wildlife_spawn_wing_burst(scene, lvl, p->pos[0], p->pos[1], p->pos[2], 0.95f,
                                                  p->colorP, p->colorA, true, dsd);
                        p->dustCooldown = 0.24f;
                    }
                }

                // Strong, rhythmic takeoff wingbeats easing naturally into cruise cadence
                float climbFrac = fminf(airT / 2.20f, 1.0f);
                flapFreq = p->isBat ? (15.5f - 4.0f * climbFrac) : (16.4f - 5.8f * climbFrac);
                flapAmp  = p->isBat ? (0.96f - 0.20f * climbFrac) : (1.04f - 0.28f * climbFrac);

                float rawDown = fmaxf(0.0f, -cosf(p->flapPhase));
                float downStroke = rawDown * sqrtf(rawDown);

                // Secondary low-altitude wing-wash dust puff on the first power-stroke near the ground
                if (!p->isBat && downStroke > 0.76f && p->dustCooldown <= 0.0f) {
                    float gy = p->home[1];
                    if (wildlife_surface_y(scene, p->pos[0], p->pos[2], &gy) && p->pos[1] - gy < 155.0f) {
                        float wash = 1.0f - fminf(fmaxf((p->pos[1] - gy) / 155.0f, 0.0f), 1.0f);
                        uint32_t dsd = (uint32_t) (t * 1000.0f) ^ ((uint32_t) i * 16777619u);
                        wildlife_spawn_wing_burst(scene, lvl, p->pos[0], gy, p->pos[2], 0.42f + 0.42f * wash,
                                                  p->colorP, p->colorA, false, dsd);
                        p->dustCooldown = 0.30f;
                    }
                }

                // Pure nose-aligned aerodynamic climb: velocity ALWAYS follows (yaw, flightPitch, airspeed)!
                float climbTargetY = p->home[1] + p->orbitH;
                float remainY = climbTargetY - p->pos[1];
                float targetSpd = (p->isBat ? 375.0f : 360.0f) * (0.72f + 0.28f * climbFrac);
                float wantPitch = fminf(fmaxf(remainY / 680.0f, 0.04f), 0.50f);
                float wantYawRate = p->fleeTurn * 0.52f;

                p->airspeed    += (targetSpd   - p->airspeed)    * fminf(1.0f, dt * 2.8f);
                p->flightPitch += (wantPitch   - p->flightPitch) * fminf(1.0f, dt * 3.0f);
                p->yawRate     += (wantYawRate - p->yawRate)     * fminf(1.0f, dt * 3.6f);
                p->yaw = wildlife_angle_wrap(p->yaw + p->yawRate * dt);

                float cpF = cosf(p->flightPitch), spF = sinf(p->flightPitch);
                p->vel[0] = sinf(p->yaw) * cpF * p->airspeed;
                p->vel[1] = spF * p->airspeed;
                p->vel[2] = cosf(p->yaw) * cpF * p->airspeed;
                p->pos[0] += p->vel[0] * dt;
                p->pos[1] += p->vel[1] * dt;
                p->pos[2] += p->vel[2] * dt;

                // Subtle physical vertical heave on strong downstrokes (never corrupts flightPitch!)
                bodyYOffset = downStroke * 4.5f * (1.0f - 0.55f * climbFrac);
                targetPitch = p->flightPitch;
                targetBank = fminf(fmaxf(-p->yawRate * 0.44f, -0.46f), 0.46f);

                if (airT > 2.35f || remainY < 60.0f) {
                    p->state = PERCH_SOARING;
                    p->stateTimer = 0.0f;
                }
            }
        } else if (p->state == PERCH_SOARING) {
            // STAGE 2B — GRACEFUL TANGENT-GUIDED SOARING & FLAP-GLIDE CYCLES (ZERO S-KINKS OR WOBBLE!)
            p->stateTimer += dt;
            targetFold = 0.0f;

            // Tangent vector matches the EXACT curve sign of fleeTurn so takeoff flows seamlessly into orbit!
            float turnSign = (p->fleeTurn >= 0.0f) ? 1.0f : -1.0f;
            float rx = p->pos[0] - p->home[0];
            float rz = p->pos[2] - p->home[2];
            float r = sqrtf(rx * rx + rz * rz);
            float urx = (r > 10.0f) ? (rx / r) : sinf(p->yaw);
            float urz = (r > 10.0f) ? (rz / r) : cosf(p->yaw);
            float tanX =  turnSign * urz;
            float tanZ = -turnSign * urx;
            float radErr = fminf(fmaxf((r - p->orbitRad) / 560.0f, -0.78f), 0.78f);
            float wantYaw = atan2f(tanX - urx * radErr, tanZ - urz * radErr);
            float dyaw = wildlife_angle_wrap(wantYaw - p->yaw);
            float wantYawRate = fminf(fmaxf(dyaw * 1.45f, -1.25f), 1.25f);

            // Smooth slow thermal altitude wave
            float targetY = p->home[1] + p->orbitH + 55.0f * sinf(t * 0.55f + p->phase);
            float wantPitch = fminf(fmaxf((targetY - p->pos[1]) / 540.0f, -0.22f), 0.24f);
            // Natural energy conservation: glides slightly faster when pitching down, eases when climbing
            float targetSpd = (p->isBat ? 360.0f : 335.0f) - p->flightPitch * 55.0f;

            p->airspeed    += (targetSpd   - p->airspeed)    * fminf(1.0f, dt * 2.4f);
            p->flightPitch += (wantPitch   - p->flightPitch) * fminf(1.0f, dt * 2.4f);
            p->yawRate     += (wantYawRate - p->yawRate)     * fminf(1.0f, dt * 3.2f);
            p->yaw = wildlife_angle_wrap(p->yaw + p->yawRate * dt);

            float cpF = cosf(p->flightPitch), spF = sinf(p->flightPitch);
            p->vel[0] = sinf(p->yaw) * cpF * p->airspeed;
            p->vel[1] = spF * p->airspeed;
            p->vel[2] = cosf(p->yaw) * cpF * p->airspeed;
            p->pos[0] += p->vel[0] * dt;
            p->pos[1] += p->vel[1] * dt;
            p->pos[2] += p->vel[2] * dt;

            // Authentic bird flap-then-glide rhythm (steady beats alternating with calm outstretched glides)
            float glideCyc = sinf(t * 0.56f + p->phase);
            float glideEnv = fminf(fmaxf((glideCyc + 0.20f) / 0.48f, 0.0f), 1.0f);
            glideEnv = glideEnv * glideEnv * (3.0f - 2.0f * glideEnv);
            flapFreq = p->isBat ? 10.2f : 7.4f;
            flapAmp = (p->isBat ? 0.72f : 0.60f) * (0.08f + 0.92f * glideEnv);

            targetPitch = p->flightPitch;
            targetBank = fminf(fmaxf(-p->yawRate * 0.44f, -0.46f), 0.46f);

            float hdx = p->home[0] - scene->player[0];
            float hdz = p->home[2] - scene->player[2];
            float homeMarioDist = sqrtf(hdx * hdx + hdz * hdz);
            if (p->stateTimer > 5.0f && vis > 0.45f && homeMarioDist > 680.0f) {
                p->state = PERCH_RETURNING;
                p->stateTimer = 0.0f;
            }
        } else if (p->state == PERCH_RETURNING) {
            // STAGE 3 — SMOOTH CURVED APPROACH, AERODYNAMIC LANDING FLARE & SEAMLESS TOUCHDOWN!
            p->stateTimer += dt;
            float tx = p->home[0] - p->pos[0];
            float ty = p->home[1] - p->pos[1];
            float tz = p->home[2] - p->pos[2];
            float distH = sqrtf(tx * tx + tz * tz);
            float dist3 = sqrtf(tx * tx + ty * ty + tz * tz);

            if (mDist3D < 340.0f || vis < 0.25f) {
                wildlife_start_takeoff(p, scene->player, false);
            } else if (dist3 < 20.0f || p->stateTimer > 16.0f) {
                // Seamless touchdown: preserve arrival heading (no 180-deg snap!), cushion legs & puff dust!
                p->pos[0] = p->home[0]; p->pos[1] = p->home[1]; p->pos[2] = p->home[2];
                p->homeYaw = p->yaw;
                p->vel[0] = p->vel[1] = p->vel[2] = 0.0f;
                p->airspeed = 0.0f;
                p->yawRate = 0.0f;
                p->flightPitch = 0.0f;
                p->bank = 0.0f;
                p->landingDip = 1.0f;
                p->state = PERCH_IDLE;
                p->idleAct = IDLE_LOOK;
                p->actTimer = 2.0f;
                p->stateTimer = 0.0f;
                if (!p->isBat && p->spotKind != 1) {
                    uint32_t dsd = (uint32_t) (t * 1000.0f) ^ ((uint32_t) i * 1103515245u);
                    wildlife_spawn_wing_burst(scene, lvl, p->pos[0], p->pos[1], p->pos[2], 0.68f,
                                              p->colorP, p->colorA, false, dsd);
                }
            } else {
                // Smooth flare factor 0 (cruise descent) -> 1 (final braking hover-touchdown in last 180u)
                float flare = 1.0f - fminf(fmaxf((dist3 - 24.0f) / 160.0f, 0.0f), 1.0f);
                flare = flare * flare * (3.0f - 2.0f * flare);

                // Steer smoothly toward home with capped turn rate (wide graceful banking turn, never jerky!)
                if (distH > 12.0f) {
                    float wantYaw = atan2f(tx, tz);
                    float dyaw = wildlife_angle_wrap(wantYaw - p->yaw);
                    float maxRate = 1.85f + 1.20f * flare;
                    float wantYawRate = fminf(fmaxf(dyaw * (2.2f + 2.6f * flare), -maxRate), maxRate);
                    p->yawRate += (wantYawRate - p->yawRate) * fminf(1.0f, dt * 4.5f);
                } else {
                    p->yawRate *= fmaxf(0.0f, 1.0f - dt * 6.0f);
                }
                p->yaw = wildlife_angle_wrap(p->yaw + p->yawRate * dt);

                // Smooth speed & glide-slope profile
                float targetSpd = fminf(335.0f, 82.0f + dist3 * 0.42f);
                float wantPitch = fminf(fmaxf(atan2f(ty, fmaxf(distH, 55.0f)), -0.34f), 0.14f);
                p->airspeed    += (targetSpd - p->airspeed)    * fminf(1.0f, dt * 3.4f);
                p->flightPitch += (wantPitch - p->flightPitch) * fminf(1.0f, dt * 3.6f);

                // Cruise along nose vector; in final flare smoothly guide directly onto exact perch point
                float cpF = cosf(p->flightPitch), spF = sinf(p->flightPitch);
                float noseVx = sinf(p->yaw) * cpF * p->airspeed;
                float noseVy = spF * p->airspeed;
                float noseVz = cosf(p->yaw) * cpF * p->airspeed;
                float inv3 = 1.0f / fmaxf(dist3, 1.0f);
                float directVx = tx * inv3 * p->airspeed;
                float directVy = ty * inv3 * p->airspeed;
                float directVz = tz * inv3 * p->airspeed;
                float guide = flare * 0.85f;

                p->vel[0] = noseVx + (directVx - noseVx) * guide;
                p->vel[1] = noseVy + (directVy - noseVy) * guide;
                p->vel[2] = noseVz + (directVz - noseVz) * guide;
                p->pos[0] += p->vel[0] * dt;
                p->pos[1] += p->vel[1] * dt;
                p->pos[2] += p->vel[2] * dt;

                // Pre-touchdown wing-braking downwash puff right before feet touch down
                if (!p->isBat && p->spotKind != 1 && dist3 < 92.0f && p->dustCooldown <= 0.0f) {
                    uint32_t dsd = (uint32_t) (t * 1000.0f) ^ ((uint32_t) i * 2246822519u);
                    wildlife_spawn_wing_burst(scene, lvl, p->home[0], p->home[1], p->home[2], 0.48f,
                                              p->colorP, p->colorA, false, dsd);
                    p->dustCooldown = 0.36f;
                }

                // Graceful aerodynamic braking flare: nose rises smoothly, wings level & beat to brake, then fold!
                targetPitch = p->flightPitch * (1.0f - flare) + 0.38f * flare;
                targetBank = fminf(fmaxf(-p->yawRate * 0.42f, -0.42f), 0.42f) * (1.0f - flare);
                targetFold = fminf(fmaxf(1.0f - (dist3 - 18.0f) / 60.0f, 0.0f), 1.0f);
                flapFreq = 8.2f + 6.8f * flare;
                flapAmp = 0.54f + 0.36f * flare;
            }
        }

        if (p->landingDip > 0.0f && (p->state == PERCH_IDLE || p->state == PERCH_ALERT)) {
            bodyYOffset -= 5.2f * sinf(p->landingDip * 3.1415926f);
        }

        // Smoothly interpolate body pitch, bank, wing fold & crisp asymmetric wing hinge angle at 60 FPS!
        p->pitch   += (targetPitch - p->pitch)   * fminf(1.0f, dt * 8.5f);
        p->bank    += (targetBank  - p->bank)    * fminf(1.0f, dt * 6.5f);
        if (!(p->state == PERCH_TAKEOFF && p->stateTimer < 0.14f)) {
            p->foldAmt += (targetFold - p->foldAmt) * fminf(1.0f, dt * (targetFold < p->foldAmt ? 14.0f : 6.0f));
            p->flapPhase += dt * flapFreq;
            if (flapAmp > 0.01f) {
                // Asymmetric crisp bird wingbeat: fast powerful snap DOWN, smooth high recovery UP!
                float s = sinf(p->flapPhase);
                float c = cosf(p->flapPhase);
                float shaped = s + 0.20f * s * c;
                float desiredWing = shaped * flapAmp + 0.08f * (1.0f - p->foldAmt);
                // Fast wing response during takeoff/braking so deep power-strokes NEVER get damped away!
                float wingTrack = (p->state == PERCH_TAKEOFF || p->state == PERCH_RETURNING) ? 28.0f : 16.0f;
                p->wingAngle += (desiredWing - p->wingAngle) * fminf(1.0f, dt * wingTrack);
            } else {
                p->wingAngle += (0.12f - p->wingAngle) * fminf(1.0f, dt * 12.0f);
            }
        }

        // Always 100% solid full size when active (only hides smoothly if storm/night sets in!)
        float scOut = p->scale * (vis < 0.99f ? (0.35f + 0.65f * vis) : 1.0f);
        float drawY = p->pos[1] + bodyYOffset;
        if (p->isBat) {
            if (nBats < 64) {
                vista_push(bats, &nBats, p->pos[0], drawY, p->pos[2], scOut, p->pitch, p->yaw, p->bank, p->wingAngle,
                           p->colorP[0], p->colorP[1], p->colorP[2], 13.0f,
                           p->colorA[0], p->colorA[1], p->colorA[2], p->foldAmt);
            }
        } else {
            if (nBirds < 192) {
                vista_push(birds, &nBirds, p->pos[0], drawY, p->pos[2], scOut, p->pitch, p->yaw, p->bank, p->wingAngle,
                           p->colorP[0], p->colorP[1], p->colorP[2], 12.0f + 0.1f * (float) p->variant,
                           p->colorA[0], p->colorA[1], p->colorA[2], p->foldAmt);
            }
        }

        // Cache real dynamic sun-aligned shadow instance:
        // - Perched tree-crown birds skip writing into sScene.shadow.buffer so they NEVER punch a sunlit hole in the tree's ground shadow!
        // - Perched platform/pillar/bridge/ground birds lock cleanly onto their exact platform surface (+70u floor guard stops bleed-through below!)
        // - Airborne birds track the real solid terrain/platform directly beneath them (no floating shadows over open sky abyss!)
        bool perchedInTree = (p->spotKind == 1 && (p->state == PERCH_IDLE || p->state == PERCH_ALERT));
        if (configShadows && vis > 0.05f && !perchedInTree) {
            float floorY = p->home[1];
            bool hasSurface = (p->state == PERCH_IDLE || p->state == PERCH_ALERT);
            if (p->state >= PERCH_TAKEOFF) {
                float gy = 0.0f;
                if (wildlife_surface_y(scene, p->pos[0], p->pos[2], &gy) && gy <= drawY + 24.0f) {
                    floorY = gy;
                    hasSurface = true;
                }
            } else if (p->spotKind == 2) {
                float gy = floorY;
                if (wildlife_surface_y(scene, p->pos[0], p->pos[2], &gy) && fabsf(gy - p->home[1]) < 90.0f) {
                    floorY = gy;
                }
            }
            if (hasSurface) {
                if (floorY > drawY) {
                    floorY = drawY;
                }
                float above = drawY - floorY;
                if (above < 950.0f) {
                    float altFade = 1.0f - fminf(fmaxf((above - 120.0f) / 830.0f, 0.0f), 1.0f);
                    float shOp = 0.88f * altFade * vis;
                    if (shOp > 0.02f) {
                        if (p->isBat) {
                            if (sNumBatShadows < 64) {
                                vista_push(sBatShadows, &sNumBatShadows, p->pos[0], drawY, p->pos[2], scOut, p->pitch, p->yaw, p->bank, p->wingAngle,
                                           floorY, shOp, 0.0f, 15.0f, 0.0f, 0.0f, 0.0f, p->foldAmt);
                            }
                        } else {
                            if (sNumBirdShadows < 192) {
                                vista_push(sBirdShadows, &sNumBirdShadows, p->pos[0], drawY, p->pos[2], scOut, p->pitch, p->yaw, p->bank, p->wingAngle,
                                           floorY, shOp, 0.0f, 14.0f, 0.0f, 0.0f, 0.0f, p->foldAmt);
                            }
                        }
                    }
                }
            }
        }
    }

    // === PART B: OVERHEAD MIGRATORY V-FORMATIONS GLIDING DIRECTLY ACROSS THE LEVEL SKY! ===
    // Sleek swept-wing VISTA_MESH_FLOCK_BIRD (kind 12.5) passing right overhead across the Castle, valleys & peaks!
    if (birdVis > 0.02f) {
        const float liftY = (1.0f - birdVis) * 1600.0f;
        const float scVis = 0.25f + 0.75f * birdVis;

        if (lvl == 1) {
            // Passes directly over Castle courtyard, gardens & front towers
            wildlife_push_crossing_vflock(flockBirds, &nFlockBirds, 48, 7, 12.5f, t,
                                          0.0f, 1650.0f + liftY, -1600.0f, 0.78f,
                                          12500.0f, 450.0f, 0.36f,
                                          72.0f * scVis, 4.8f, 0.66f, 235.0f,
                                          0.97f, 0.96f, 0.95f, 0.28f, 0.38f, 0.56f);
            wildlife_push_crossing_vflock(flockBirds, &nFlockBirds, 48, 6, 12.5f, t,
                                          -300.0f, 2350.0f + liftY, -800.0f, -2.18f,
                                          13500.0f, 480.0f, 0.84f,
                                          76.0f * scVis, 4.5f, 0.70f, 250.0f,
                                          0.94f, 0.26f, 0.18f, 0.14f, 0.44f, 0.82f);
        } else if (lvl == 2) {
            // Passes right across Bob-omb Battlefield & summit
            wildlife_push_crossing_vflock(flockBirds, &nFlockBirds, 48, 7, 12.5f, t,
                                          300.0f, 2350.0f + liftY, 200.0f, 1.05f,
                                          13500.0f, 465.0f, 0.34f,
                                          74.0f * scVis, 4.6f, 0.68f, 240.0f,
                                          0.97f, 0.96f, 0.95f, 0.24f, 0.34f, 0.52f);
            wildlife_push_crossing_vflock(flockBirds, &nFlockBirds, 48, 6, 12.5f, t,
                                          -400.0f, 3250.0f + liftY, -800.0f, -1.90f,
                                          14500.0f, 495.0f, 0.82f,
                                          78.0f * scVis, 4.4f, 0.72f, 255.0f,
                                          0.94f, 0.26f, 0.18f, 0.14f, 0.48f, 0.86f);
        } else if (lvl == 4 || lvl == 5 || lvl == 12) {
            float baseH = (lvl == 12) ? 1850.0f : fmaxf(2100.0f, scene->vista_sea_y + 2150.0f);
            wildlife_push_crossing_vflock(flockBirds, &nFlockBirds, 48, 7, 12.5f, t,
                                          0.0f, baseH + liftY, 0.0f, 0.92f,
                                          13500.0f, 470.0f, 0.35f,
                                          76.0f * scVis, 4.4f, 0.72f, 245.0f,
                                          0.96f, 0.97f, 0.99f, 0.18f, 0.22f, 0.30f);
            wildlife_push_crossing_vflock(flockBirds, &nFlockBirds, 48, 5, 12.5f, t,
                                          400.0f, baseH + 750.0f + liftY, -300.0f, -2.05f,
                                          14500.0f, 500.0f, 0.83f,
                                          74.0f * scVis, 4.5f, 0.70f, 255.0f,
                                          0.94f, 0.26f, 0.18f, 0.14f, 0.48f, 0.86f);
        } else if (lvl == 3 || lvl == 8) {
            float skyH = (lvl == 8) ? 3350.0f : 2850.0f;
            wildlife_push_crossing_vflock(flockBirds, &nFlockBirds, 48, 6, 12.5f, t,
                                          0.0f, skyH + liftY, 0.0f, 1.12f,
                                          13500.0f, 470.0f, 0.38f,
                                          74.0f * scVis, 4.5f, 0.72f, 240.0f,
                                          0.97f, 0.96f, 0.95f, 0.32f, 0.46f, 0.72f);
            wildlife_push_crossing_vflock(flockBirds, &nFlockBirds, 48, 5, 12.5f, t,
                                          -300.0f, skyH + 700.0f + liftY, 200.0f, -1.80f,
                                          14500.0f, 495.0f, 0.86f,
                                          72.0f * scVis, 4.3f, 0.75f, 250.0f,
                                          0.98f, 0.82f, 0.22f, 0.84f, 0.30f, 0.18f);
        } else if (lvl == 6 || lvl == 7) {
            float snowSkyH = (lvl == 6) ? 2450.0f : 2050.0f;
            wildlife_push_crossing_vflock(flockBirds, &nFlockBirds, 48, 6, 12.5f, t,
                                          0.0f, snowSkyH + liftY, 0.0f, 0.86f,
                                          13500.0f, 465.0f, 0.36f,
                                          72.0f * scVis, 4.6f, 0.68f, 235.0f,
                                          0.96f, 0.98f, 1.00f, 0.30f, 0.44f, 0.72f);
            wildlife_push_crossing_vflock(flockBirds, &nFlockBirds, 48, 5, 12.5f, t,
                                          200.0f, snowSkyH + 650.0f + liftY, -200.0f, -2.10f,
                                          14500.0f, 490.0f, 0.84f,
                                          70.0f * scVis, 4.4f, 0.72f, 245.0f,
                                          0.32f, 0.42f, 0.58f, 0.14f, 0.20f, 0.32f);
        } else if (lvl == 9) {
            wildlife_push_crossing_vflock(flockBirds, &nFlockBirds, 48, 5, 12.5f, t,
                                          0.0f, 2050.0f + liftY, 0.0f, 1.25f,
                                          13500.0f, 490.0f, 0.38f,
                                          76.0f * scVis, 4.1f, 0.78f, 250.0f,
                                          0.54f, 0.38f, 0.22f, 0.22f, 0.16f, 0.10f);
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
                cx = 0.0f;
                cz = (lvl == 11) ? -800.0f : 0.0f;
                cy = 900.0f + 165.0f * (float) (k % 4) + dropY;
                rx = 1650.0f + 320.0f * (float) (k % 3);
                rz = 1500.0f + 280.0f * (float) ((k + 1) % 3);
            } else {
                cx = 0.0f;
                cz = 0.0f;
                cy = 1850.0f + 220.0f * (float) (k % 3) + dropY;
                rx = 3200.0f + 480.0f * (float) (k % 3);
                rz = 2900.0f + 420.0f * (float) ((k + 1) % 3);
            }

            float spd = dir * (0.14f + 0.022f * (float) (k % 3));
            float weave = (lvl == 10 || lvl == 11) ? 280.0f : 380.0f;
            float yAmp = 130.0f + 30.0f * (float) (k % 3);
            float sc = (48.0f + 6.0f * (float) (k % 3)) * scBat;
            float fq = 10.6f + 1.0f * (float) (k % 3);
            wildlife_push_flyer(bats, &nBats, 13.0f, t,
                                cx, cy, cz, rx, rz, spd, (float) k * 1.65f + 0.25f, weave, yAmp,
                                sc, fq, 0.18f,
                                0.11f, 0.10f, 0.14f,
                                0.17f, 0.13f, 0.21f);
        }
    }

    // === PART D: UPDATE & COLLECT WING-WASH DUST / SNOW PUFFS & FLUTTERING FEATHERS ===
    struct VistaInstance dustInst[MAX_WILDLIFE_DUST], featherInst[32];
    int nDust = 0, nFeathers = 0;
    for (int k = 0; k < MAX_WILDLIFE_DUST; k++) {
        struct WildlifeDust *d = &sWildlifeDust[k];
        if (!d->active) {
            continue;
        }
        d->age += dt;
        if (d->age >= d->life) {
            d->active = false;
            continue;
        }
        float frac = d->age / d->life;
        if (d->isFeather) {
            // Feather flutters gently downward with sinusoidal side-to-side slipstream sway!
            float drag = expf(-2.6f * dt);
            d->vel[0] *= drag;
            d->vel[2] *= drag;
            d->vel[1] += (-45.0f - d->vel[1] * 2.4f) * dt;
            float sway = sinf(t * 5.8f + (float) k * 1.9f) * 32.0f;
            d->pos[0] += (d->vel[0] + cosf(d->yaw) * sway) * dt;
            d->pos[1] += d->vel[1] * dt;
            d->pos[2] += (d->vel[2] - sinf(d->yaw) * sway) * dt;
            d->yaw   += d->spinY * dt;
            d->pitch += d->spinP * dt;
            d->bank   = sinf(t * 5.8f + (float) k * 1.9f) * 0.72f;
            float sc = d->startScale + (d->endScale - d->startScale) * frac;
            float alpha = (1.0f - frac * frac);
            if (nFeathers < 32) {
                vista_push(featherInst, &nFeathers, d->pos[0], d->pos[1], d->pos[2], sc, d->pitch, d->yaw, d->bank, 0.0f,
                           d->col[0], d->col[1], d->col[2], 18.0f, d->col[0], d->col[1], d->col[2], alpha);
            }
        } else {
            // Wing-wash dust/snow cloud decelerates smoothly by air drag, expands, and dissipates softly!
            float drag = expf(-3.6f * dt);
            d->vel[0] *= drag;
            d->vel[1] = d->vel[1] * drag + 8.0f * dt;
            d->vel[2] *= drag;
            d->pos[0] += d->vel[0] * dt;
            d->pos[1] += d->vel[1] * dt;
            d->pos[2] += d->vel[2] * dt;
            d->yaw   += d->spinY * dt;
            d->pitch += d->spinP * dt;
            float expand = 1.0f - (1.0f - frac) * (1.0f - frac);
            float sc = d->startScale + (d->endScale - d->startScale) * expand;
            float fadeIn = fminf(frac / 0.14f, 1.0f);
            float fadeOut = 1.0f - frac;
            float alpha = fadeIn * fadeOut * fadeOut;
            if (nDust < MAX_WILDLIFE_DUST) {
                vista_push(dustInst, &nDust, d->pos[0], d->pos[1], d->pos[2], sc, d->pitch, d->yaw, d->bank, 0.0f,
                           d->col[0], d->col[1], d->col[2], 17.0f, d->col[0], d->col[1], d->col[2], alpha);
            }
        }
    }

    if (nBirds == 0 && nFlockBirds == 0 && nBats == 0 && nDust == 0 && nFeathers == 0) {
        return;
    }

    next_view(sScene.scene.buffer, 0, 0, sSceneWidth, sSceneHeight, BGFX_CLEAR_NONE, 0);
    sViewportChanged = true;
    // Double-sided 100% opaque solid 3D rendering (no backface culling, alpha=0.0 caster mark -> ZERO SSAO/transparency artifacts!)
    const uint64_t wildlifeState = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z
        | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_MSAA;
    submit_vista_mesh_state(VISTA_MESH_BIRD,       birds,      nBirds,      u, wildlifeState);
    submit_vista_mesh_state(VISTA_MESH_FLOCK_BIRD, flockBirds, nFlockBirds, u, wildlifeState);
    submit_vista_mesh_state(VISTA_MESH_BAT,        bats,       nBats,       u, wildlifeState);
    // Translucent alpha-blended wing-wash dust puffs & fluttering feathers (RGB-only so scene caster/ground alpha stays untouched!)
    const uint64_t dustState = BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_BLEND_ALPHA | BGFX_STATE_MSAA;
    submit_vista_mesh_state(VISTA_MESH_PUFF,    dustInst,    nDust,     u, dustState);
    submit_vista_mesh_state(VISTA_MESH_FEATHER, featherInst, nFeathers, u, dustState);
}

static bool wildlife_has_shadows(void) {
    return sVista.ready && configShadows && (sNumBirdShadows > 0 || sNumBatShadows > 0);
}

static void draw_wildlife_shadows(void) {
    if (!wildlife_has_shadows()) {
        return;
    }
    const float zeroU[8][4] = { { 0 } };
    const uint64_t shadowState = WRITE_COLOR | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS;
    submit_vista_mesh_state(VISTA_MESH_BIRD, sBirdShadows, sNumBirdShadows, zeroU, shadowState);
    submit_vista_mesh_state(VISTA_MESH_BAT,  sBatShadows,  sNumBatShadows,  zeroU, shadowState);
}

// === INTERACTIVE 3D UNDERWATER FISH SCHOOLS (KOI, COASTAL REEF FISH & ALPINE TROUT!) ===
#define MAX_WILDLIFE_FISH 48

struct WildlifeFish {
    float home[3];
    float waterY;
    float radius;
    float pos[3];
    float yaw, pitch, bank;
    float yawRate, speed;
    float swimPhase;
    float panic;
    float phase;
    float scale;
    float colP[3], colA[3];
    float orbitDir;
    bool active;
};

static struct {
    struct WildlifeFish list[MAX_WILDLIFE_FISH];
    int count;
    int lastAreaKey;
} sFish;

static void wildlife_add_fish_school(float cx, float cy, float cz, float waterY, float radius,
                                     int nFish, int style, uint32_t *sd) {
    // 0=Golden/Orange Koi (Castle moat), 1=Tropical Reef (JRB/THI), 2=Silver-Cyan Cavern (DDD/HMC/WDW)
    static const float palP[6][3] = {
        { 0.98f, 0.46f, 0.10f }, // Vibrant Koi Orange
        { 0.99f, 0.80f, 0.18f }, // Golden Koi
        { 0.96f, 0.95f, 0.94f }, // Pearl Koi
        { 0.16f, 0.72f, 0.96f }, // Tropical Blue Tang
        { 0.98f, 0.56f, 0.16f }, // Coral Clownfish
        { 0.62f, 0.82f, 0.92f }, // Silvery Cavern Trout
    };
    static const float palA[6][3] = {
        { 1.00f, 0.92f, 0.74f },
        { 0.96f, 0.36f, 0.10f },
        { 0.96f, 0.24f, 0.14f },
        { 0.98f, 0.88f, 0.20f },
        { 0.98f, 0.96f, 0.94f },
        { 0.26f, 0.56f, 0.82f },
    };
    float dir = (wildlife_rand01(sd) > 0.5f) ? 1.0f : -1.0f;
    for (int k = 0; k < nFish && sFish.count < MAX_WILDLIFE_FISH; k++) {
        struct WildlifeFish *f = &sFish.list[sFish.count++];
        memset(f, 0, sizeof(*f));
        float ang = (float) k * (6.2831853f / (float) nFish) + wildlife_rand01(sd) * 0.6f;
        float r = radius * (0.28f + 0.62f * wildlife_rand01(sd));
        f->home[0] = cx;
        f->home[1] = cy;
        f->home[2] = cz;
        f->waterY = waterY;
        f->radius = radius;
        f->pos[0] = cx + cosf(ang) * r;
        f->pos[1] = cy + (wildlife_rand01(sd) - 0.5f) * 90.0f;
        if (f->pos[1] > waterY - 48.0f) f->pos[1] = waterY - 48.0f;
        f->pos[2] = cz + sinf(ang) * r;
        f->yaw = ang + dir * 1.57f;
        f->speed = 115.0f + 35.0f * wildlife_rand01(sd);
        f->phase = wildlife_rand01(sd) * 6.2831853f;
        f->swimPhase = f->phase;
        f->scale = 24.0f + 9.0f * wildlife_rand01(sd);
        f->orbitDir = dir;
        int pi = (style == 0) ? (k % 3) : (style == 1 ? (3 + (k % 2)) : (k % 3 == 0 ? 3 : 5));
        f->colP[0] = palP[pi][0]; f->colP[1] = palP[pi][1]; f->colP[2] = palP[pi][2];
        f->colA[0] = palA[pi][0]; f->colA[1] = palA[pi][1]; f->colA[2] = palA[pi][2];
        f->active = true;
    }
}

static void wildlife_init_level_fish(int lvl, int areaKey) {
    memset(&sFish, 0, sizeof(sFish));
    sFish.lastAreaKey = areaKey;
    uint32_t sd = (uint32_t) areaKey * 2654435761u ^ 0x4F1BBCDCu;
    if (lvl == 1) {
        // Castle Grounds: Koi schools swimming in the left moat, right moat & waterfall lagoon!
        wildlife_add_fish_school(-2150.0f, -1120.0f,  1550.0f, -1021.0f, 420.0f, 8, 0, &sd);
        wildlife_add_fish_school( 2200.0f, -1120.0f,  1650.0f, -1021.0f, 420.0f, 8, 0, &sd);
        wildlife_add_fish_school( 3350.0f,  -880.0f, -1950.0f,  -716.0f, 460.0f, 7, 0, &sd);
        wildlife_add_fish_school(-3300.0f, -1120.0f,  -600.0f, -1021.0f, 380.0f, 6, 0, &sd);
    } else if (lvl == 12) {
        // Jolly Roger Bay: coastal reef fish schools in the main bay & around the sunken ship!
        wildlife_add_fish_school(  600.0f,   560.0f,  1950.0f,  1024.0f, 580.0f, 9, 1, &sd);
        wildlife_add_fish_school( 2200.0f,  -450.0f,   400.0f,  1024.0f, 680.0f, 9, 1, &sd);
        wildlife_add_fish_school( 3600.0f, -1350.0f, -1100.0f,  1024.0f, 640.0f, 8, 1, &sd);
        wildlife_add_fish_school( 1100.0f, -1100.0f, -1800.0f,  1024.0f, 620.0f, 8, 2, &sd);
    } else if (lvl == 13) {
        // Dire, Dire Docks: deep cavern & submarine dock fish schools!
        wildlife_add_fish_school(-2600.0f,  -680.0f,   200.0f,     0.0f, 640.0f, 9, 1, &sd);
        wildlife_add_fish_school(-1200.0f, -1350.0f, -1400.0f,     0.0f, 680.0f, 9, 2, &sd);
        wildlife_add_fish_school( 2100.0f,  -650.0f,   300.0f,     0.0f, 620.0f, 8, 2, &sd);
    } else if (lvl == 5) {
        // Tiny-Huge Island: sunny coastal beach shallows!
        wildlife_add_fish_school( 2400.0f, -3350.0f,  2600.0f, -3180.0f, 520.0f, 8, 1, &sd);
        wildlife_add_fish_school(-2500.0f, -3350.0f,  2100.0f, -3180.0f, 520.0f, 8, 1, &sd);
    } else if (lvl == 15) {
        // Hazy Maze Cave: glowing silver cavern fish swimming in Dorrie's subterranean lake!
        wildlife_add_fish_school(-5100.0f,  -720.0f,  1350.0f,  -512.0f, 620.0f, 10, 2, &sd);
        wildlife_add_fish_school(-3600.0f,  -760.0f,  2400.0f,  -512.0f, 580.0f,  9, 2, &sd);
    }
}

static void draw_wildlife_fish(void) {
    const struct SceneEffects *scene = &gSceneEffects;
    const struct SceneDay *day = &scene->day;
    if (!sVista.ready || !scene->valid || !configWater) {
        return;
    }
    const int lvl = scene->vista_level;
    if (lvl != 1 && lvl != 5 && lvl != 12 && lvl != 13 && lvl != 15) {
        return;
    }
    const int areaKey = lvl * 4 + (lvl == 5 && scene->vista_sea_y > -2000.0f ? 1 : 0);
    if (sFish.lastAreaKey != areaKey) {
        wildlife_init_level_fish(lvl, areaKey);
    }
    if (sFish.count == 0) {
        return;
    }
    // Skip Castle Grounds fish if the moat has been drained (water level below moat floor!)
    if (lvl == 1 && scene->particles.water_level < -1500.0f && scene->underwater) {
        return;
    }

    const float t = sTime;
    const float dt = fminf(1.0f / (30.0f * (float) (gFramesPerUpdate > 0 ? gFramesPerUpdate : 1)), 0.05f);
    struct VistaInstance fishInst[MAX_WILDLIFE_FISH];
    int nFish = 0;

    for (int i = 0; i < sFish.count; i++) {
        struct WildlifeFish *f = &sFish.list[i];
        if (!f->active) {
            continue;
        }
        float mdx = f->pos[0] - scene->player[0];
        float mdy = f->pos[1] - scene->player[1];
        float mdz = f->pos[2] - scene->player[2];
        float mDist = sqrtf(mdx * mdx + mdy * mdy + mdz * mdz);

        bool scared = (mDist < 420.0f && scene->player[1] < f->waterY + 120.0f);
        f->panic += ((scared ? 1.0f : 0.0f) - f->panic) * fminf(1.0f, dt * (scared ? 5.5f : 1.4f));

        // Smooth tangent orbit around home pool + darting evasion away from Mario!
        float rx = f->pos[0] - f->home[0];
        float rz = f->pos[2] - f->home[2];
        float r = sqrtf(rx * rx + rz * rz);
        float urx = (r > 10.0f) ? (rx / r) : sinf(f->yaw);
        float urz = (r > 10.0f) ? (rz / r) : cosf(f->yaw);
        float tanX =  f->orbitDir * urz;
        float tanZ = -f->orbitDir * urx;
        float radErr = fminf(fmaxf((r - f->radius * 0.65f) / (f->radius * 0.55f), -0.85f), 0.85f);
        float desX = tanX - urx * radErr;
        float desZ = tanZ - urz * radErr;

        if (f->panic > 0.05f && mDist > 5.0f) {
            float ax = mdx / mDist, az = mdz / mDist;
            desX = desX * (1.0f - f->panic * 0.85f) + ax * (f->panic * 1.45f);
            desZ = desZ * (1.0f - f->panic * 0.85f) + az * (f->panic * 1.45f);
        }
        float wantYaw = atan2f(desX, desZ);
        float dyaw = wildlife_angle_wrap(wantYaw - f->yaw);
        float maxTurn = 2.2f + 3.2f * f->panic;
        float wantYawRate = fminf(fmaxf(dyaw * (2.6f + 2.8f * f->panic), -maxTurn), maxTurn);
        f->yawRate += (wantYawRate - f->yawRate) * fminf(1.0f, dt * 4.5f);
        f->yaw = wildlife_angle_wrap(f->yaw + f->yawRate * dt);

        float targetY = f->home[1] + 55.0f * sinf(t * 0.65f + f->phase) - 45.0f * f->panic;
        if (targetY > f->waterY - 46.0f) {
            targetY = f->waterY - 46.0f;
        }
        float wantPitch = fminf(fmaxf((targetY - f->pos[1]) / 240.0f, -0.32f), 0.32f);
        f->pitch += (wantPitch - f->pitch) * fminf(1.0f, dt * 3.5f);
        float targetBank = fminf(fmaxf(-f->yawRate * 0.16f, -0.32f), 0.32f);
        f->bank += (targetBank - f->bank) * fminf(1.0f, dt * 5.0f);

        float targetSpd = (120.0f + 22.0f * sinf(t * 0.9f + f->phase)) * (1.0f + 1.85f * f->panic);
        f->speed += (targetSpd - f->speed) * fminf(1.0f, dt * (scared ? 6.0f : 2.2f));
        float cp = cosf(f->pitch), sp = sinf(f->pitch);
        f->pos[0] += sinf(f->yaw) * cp * f->speed * dt;
        f->pos[1] += sp * f->speed * dt;
        f->pos[2] += cosf(f->yaw) * cp * f->speed * dt;
        if (f->pos[1] > f->waterY - 42.0f) {
            f->pos[1] = f->waterY - 42.0f;
        }

        // Tail-beat frequency matches swim speed smoothly (calm lazy swish -> rapid darting kicks!)
        f->swimPhase += dt * (6.8f + 11.5f * f->panic);
        if (f->swimPhase > 628.3185f) {
            f->swimPhase -= 628.3185f;
        }

        // Only draw within reasonable view distance of camera
        float cdx = f->pos[0] - scene->camera[0], cdz = f->pos[2] - scene->camera[2];
        if (cdx * cdx + cdz * cdz > 4800.0f * 4800.0f) {
            continue;
        }
        // Pass submerged depth below water surface in accent.w for subtle turquoise absorption when viewed from above!
        float subDepth = scene->underwater ? 0.0f : fminf(fmaxf((f->waterY - f->pos[1]) / 320.0f, 0.0f), 1.0f);
        vista_push(fishInst, &nFish, f->pos[0], f->pos[1], f->pos[2], f->scale, f->pitch, f->yaw, f->bank, f->swimPhase,
                   f->colP[0], f->colP[1], f->colP[2], 19.0f,
                   f->colA[0], f->colA[1], f->colA[2], subDepth);
    }

    if (nFish == 0) {
        return;
    }
    float u[8][4] = { { 0 } };
    u[0][3] = day->active ? day->night : 0.0f;
    u[1][3] = configClouds ? fminf(fmaxf(scene->clouds, 0.0f), 1.0f) : 0.0f;
    u[2][3] = day->active ? (day->own_haze * (1.0f - day->night)) : 0.0f;
    u[4][3] = day->active ? day->bright : 1.0f;
    u[5][2] = t;

    next_view(sScene.scene.buffer, 0, 0, sSceneWidth, sSceneHeight, BGFX_CLEAR_NONE, 0);
    sViewportChanged = true;
    const uint64_t fishState = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z
        | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_MSAA;
    submit_vista_mesh_state(VISTA_MESH_FISH, fishInst, nFish, u, fishState);
}

// Draws silky-smooth iridescent 3D liquid soap/water bubbles (MODEL_WATER_BOMB) in two exact convex passes
// (back wall first, then glossy front wall) with live sky/sun reflection, thin-film rainbow Fresnel & wobble!
static void draw_water_bombs(void) {
    const struct SceneEffects *scene = &gSceneEffects;
    const struct SceneDay *day = &scene->day;
    if (!sVista.ready || !scene->valid || scene->num_water_bombs <= 0) {
        return;
    }

    const float now = scene->particles.halfway ? 0.5f : 1.0f;
    struct VistaInstance backInst[MAX_SCENE_WATER_BOMBS];
    struct VistaInstance frontInst[MAX_SCENE_WATER_BOMBS];
    int nBack = 0, nFront = 0;

    for (int i = 0; i < scene->num_water_bombs && i < MAX_SCENE_WATER_BOMBS; i++) {
        const struct SceneWaterBomb *wb = &scene->water_bombs[i];
        float px = wb->last_pos[0] + (wb->pos[0] - wb->last_pos[0]) * now;
        float py = wb->last_pos[1] + (wb->pos[1] - wb->last_pos[1]) * now;
        float pz = wb->last_pos[2] + (wb->pos[2] - wb->last_pos[2]) * now;
        float sx = wb->last_scale[0] + (wb->scale[0] - wb->last_scale[0]) * now;
        float sy = wb->last_scale[1] + (wb->scale[1] - wb->last_scale[1]) * now;
        float sz = wb->last_scale[2] + (wb->scale[2] - wb->last_scale[2]) * now;
        float sXZ = 0.5f * (sx + sz);
        if (sXZ < 0.05f || sy < 0.05f) {
            continue;
        }
        float radXZ = 77.0f * sXZ;
        float radY  = 77.0f * sy;
        float squash = fabsf(sy - sXZ);
        vista_push(backInst,  &nBack,  px, py, pz, radXZ, radY, wb->yaw, wb->pitch, wb->phase,
                   0.0f, squash, 0.0f, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f);
        vista_push(frontInst, &nFront, px, py, pz, radXZ, radY, wb->yaw, wb->pitch, wb->phase,
                   1.0f, squash, 0.0f, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    }
    if (nFront == 0) {
        return;
    }

    float u[8][4] = { { 0 } };
    for (int c = 0; c < 3; c++) {
        u[0][c] = day->active ? day->horizon[c] : (c == 0 ? 0.68f : c == 1 ? 0.84f : 0.98f);
        u[1][c] = day->active ? day->top[c]     : (c == 0 ? 0.24f : c == 1 ? 0.52f : 0.92f);
        u[2][c] = day->active ? day->under[c]   : (c == 0 ? 0.56f : c == 1 ? 0.66f : 0.78f);
        u[3][c] = scene->haze_color[c];
        u[4][c] = day->active ? day->sun[c] : day->light_from[c];
    }
    u[0][3] = day->active ? day->night : 0.0f;
    u[1][3] = configClouds ? fminf(fmaxf(scene->clouds, 0.0f), 1.0f) : 0.0f;
    u[2][3] = day->active ? (day->own_haze * (1.0f - day->night)) : 0.0f;
    u[4][3] = day->active ? day->bright : 1.0f;
    u[5][0] = fminf(fmaxf(scene->wetness, 0.0f), 1.0f);
    u[5][1] = fminf(fmaxf(scene->cloud_cover, 0.0f), 1.0f);
    u[5][2] = sTime;

    next_view(sScene.scene.buffer, 0, 0, sSceneWidth, sSceneHeight, BGFX_CLEAR_NONE, 0);
    sViewportChanged = true;
    // Premultiplied alpha (no WRITE_A so scene SSAO/shadow mask underneath stays untouched!)
    const uint64_t blend = BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_MSAA
        | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);
    submit_vista_mesh_state(VISTA_MESH_WATER_BOMB, backInst,  nBack,  u, blend | BGFX_STATE_CULL_CCW);
    submit_vista_mesh_state(VISTA_MESH_WATER_BOMB, frontInst, nFront, u, blend | BGFX_STATE_CULL_CW);
}
