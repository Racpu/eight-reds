#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "grass.h"
#include "../graphics_options.h"

#define BLOCK 16 // Cells along the side of a block. Those out of sight are skipped at once.
#define CACHE_SLOTS 2048
#define CACHE_POOL_SIZE 163840
#define CACHE_MAX_PER_TRI 1536

struct GrassCacheEntry {
    uint32_t gen;
    float p[3][3];
    float shades[3][4];
    float center[3];
    float radius;
    float steepness;
    float min_xz[2], max_xz[2];
    uint32_t offset;
    uint16_t count;
};

static struct GrassCacheEntry sCache[CACHE_SLOTS];
static struct GrassTuft *sCachePool;
static uint32_t sCacheUsed;
static uint32_t sCacheGen = 1;
static float sCacheCell;

static struct {
    float camera[3];
    float axes[3][3]; // z points away from the camera
    float slope[2];   // Of the sides of the view
    float length[2];  // Of the vectors (1, slope)
    float cell;
    float full;
    float range;
} view;

static struct GrassTuft *tufts;
static size_t num_tufts, max_tufts;

void grass_begin(float aspect, float spacing, float full, float range) {
    const struct SceneEffects *scene = &gSceneEffects;
    for (int i = 0; i < 3; i++) {
        view.camera[i] = scene->camera[i];
        for (int j = 0; j < 3; j++) {
            view.axes[i][j] = j == 2 ? -scene->axes[i][j] : scene->axes[i][j];
        }
    }
    view.slope[0] = scene->tan_half_fov * aspect;
    view.slope[1] = scene->tan_half_fov;
    for (int i = 0; i < 2; i++) {
        view.length[i] = sqrtf(1.0f + view.slope[i] * view.slope[i]);
    }
    view.cell = spacing;
    view.full = full;
    view.range = range;
    // Keep the dense grass blade cache warm instead of thrashing it when wider flower/bush/rock passes run
    if (spacing <= 12.0f && spacing != sCacheCell) {
        sCacheCell = spacing;
        sCacheUsed = 0;
        if (++sCacheGen == 0) {
            memset(sCache, 0, sizeof(sCache));
            sCacheGen = 1;
        }
    }
}

// The part of the tufts that is left at a distance. The same as in the shader.
static float density(float distance) {
    float d = distance <= view.full ? 1.0f : powf(view.full / distance, 1.4f);
    float end = (view.range - distance) / (0.3f * view.range);
    return end >= 1.0f ? d : end > 0.0f ? d * end : 0.0f;
}

static bool in_view(const float p[3], float radius) {
    float seen[3];
    for (int j = 0; j < 3; j++) {
        seen[j] = 0.0f;
        for (int i = 0; i < 3; i++) {
            seen[j] += (p[i] - view.camera[i]) * view.axes[i][j];
        }
    }
    return seen[2] > -radius && fabsf(seen[0]) - seen[2] * view.slope[0] < radius * view.length[0]
           && fabsf(seen[1]) - seen[2] * view.slope[1] < radius * view.length[1];
}

static uint32_t scramble(uint32_t v) {
    v ^= v >> 16;
    v *= 0x7FEB352D;
    v ^= v >> 15;
    v *= 0x846CA68B;
    return v ^ (v >> 16);
}

static uint8_t to_byte(float v) {
    return v <= 0.0f ? 0 : v >= 1.0f ? 255 : (uint8_t) (v * 255.0f + 0.5f);
}

static struct GrassTuft *new_tuft(void) {
    if (num_tufts == max_tufts) {
        size_t size = max_tufts == 0 ? 4096 : 2 * max_tufts;
        struct GrassTuft *larger = realloc(tufts, size * sizeof(*tufts));
        if (larger == NULL) {
            return NULL;
        }
        tufts = larger;
        max_tufts = size;
    }
    return &tufts[num_tufts++];
}

// Darkens and pushes away what is under characters and objects
static void apply_shadows(struct GrassTuft *t, const struct SceneShadow *const *shadows, int count) {
    float light = 1.0f, push[2] = { 0.0f, 0.0f };
    for (int i = 0; i < count; i++) {
        const struct SceneShadow *s = shadows[i];
        float dx = t->position[0] - s->position[0], dz = t->position[2] - s->position[2];
        float distance = sqrtf(dx * dx + dz * dz);
        if (distance < s->radius) {
            float edge = (s->radius - distance) / (0.35f * s->radius);
            light *= 1.0f - s->opacity * (edge < 1.0f ? edge : 1.0f);
        }
        float reach = s->radius < 55.0f ? s->radius : 55.0f;
        if (s->height < 40.0f && distance < reach) {
            float k = (1.0f - distance / reach) * (1.0f - s->height / 40.0f) * 1.6f;
            k = k < 1.0f ? k : 1.0f;
            push[0] += distance > 0.5f ? dx / distance * k : k;
            push[1] += distance > 0.5f ? dz / distance * k : 0.0f;
        }
    }
    for (int i = 0; i < 3; i++) {
        t->shade[i] = (uint8_t) (t->shade[i] * light);
    }
    for (int i = 0; i < 2; i++) {
        t->lean[2 + i] = (int8_t) (fmaxf(-1.0f, fminf(1.0f, push[i])) * 127.0f);
    }
}

static uint32_t hash_triangle(const float p[3][3], const float shades[3][4]) {
    uint32_t h = 2166136261u;
    const uint32_t *w1 = (const uint32_t *) p;
    const uint32_t *w2 = (const uint32_t *) shades;
    for (int i = 0; i < 9; i++) {
        h = (h ^ w1[i]) * 16777619u;
    }
    for (int i = 0; i < 12; i++) {
        h = (h ^ w2[i]) * 16777619u;
    }
    return h;
}

static const struct GrassTuft *emit_cached_tufts(const struct GrassCacheEntry *e, size_t *count) {
    if (e->count == 0) {
        return tufts;
    }
    float dx = e->center[0] - view.camera[0];
    float dy = e->center[1] - view.camera[1];
    float dz = e->center[2] - view.camera[2];
    float dist = sqrtf(dx * dx + dy * dy + dz * dz);
    if (dist - e->radius > view.range || !in_view(e->center, e->radius)) {
        return tufts;
    }
    float nearest = dist - e->radius;
    uint32_t kept = (uint32_t) (density(nearest > 0.0f ? nearest : 0.0f) * 65535.0f);
    if (kept == 0) {
        return tufts;
    }
    const struct SceneShadow *shadows[MAX_SCENE_SHADOWS];
    int num_shadows = 0;
    for (int i = 0; i < gSceneEffects.num_shadows; i++) {
        const struct SceneShadow *s = &gSceneEffects.shadows[i];
        if (s->position[0] + s->radius >= e->min_xz[0] && s->position[0] - s->radius <= e->max_xz[0]
            && s->position[2] + s->radius >= e->min_xz[1] && s->position[2] - s->radius <= e->max_xz[1]
            && fabsf(s->position[1] - e->center[1]) < 60.0f + (s->radius + e->radius) * (1.0f + e->steepness)) {
            shadows[num_shadows++] = s;
        }
    }
    const struct GrassTuft *src = &sCachePool[e->offset];
    for (uint16_t i = 0; i < e->count; i++) {
        if (src[i].rank >= kept) {
            continue;
        }
        struct GrassTuft *t = new_tuft();
        if (t == NULL) {
            break;
        }
        *t = src[i];
        if (num_shadows > 0) {
            apply_shadows(t, shadows, num_shadows);
        }
    }
    *count = num_tufts;
    return tufts;
}

const struct GrassTuft *grass_on_triangle(const float origin[3], const float turn[2], const float p[3][3], const float shades[3][4], size_t *count) {
    num_tufts = *count = 0;

    bool is_static = view.cell <= 12.0f && origin[0] == 0.0f && origin[1] == 0.0f && origin[2] == 0.0f
                     && turn[0] == 1.0f && turn[1] == 0.0f;
    uint32_t slot = 0;
    if (is_static) {
        slot = hash_triangle(p, shades) & (CACHE_SLOTS - 1);
        struct GrassCacheEntry *e = &sCache[slot];
        if (e->gen == sCacheGen && memcmp(e->p, p, sizeof(e->p)) == 0 && memcmp(e->shades, shades, sizeof(e->shades)) == 0) {
            return emit_cached_tufts(e, count);
        }
    }

    float a[3], b[3], n[3];
    for (int i = 0; i < 3; i++) {
        a[i] = p[1][i] - p[0][i];
        b[i] = p[2][i] - p[0][i];
    }
    n[0] = a[1] * b[2] - a[2] * b[1];
    n[1] = a[2] * b[0] - a[0] * b[2];
    n[2] = a[0] * b[1] - a[1] * b[0];
    float length = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (!(fabsf(n[1]) > 0.6f * length)) {
        return tufts; // Too steep, or nothing at all
    }
    float slope_x = -n[0] / n[1], slope_z = -n[2] / n[1]; // How the height changes
    float steepness = sqrtf(slope_x * slope_x + slope_z * slope_z);
    float up = n[1] < 0.0f ? -1.0f : 1.0f;

    // The weights of the corners change evenly along x and z
    float weight[3][3];
    for (int i = 0; i < 3; i++) {
        const float *q = p[(i + 1) % 3], *r = p[(i + 2) % 3];
        weight[i][0] = (r[2] - q[2]) / n[1];
        weight[i][1] = -(r[0] - q[0]) / n[1];
        weight[i][2] = -(weight[i][0] * q[0] + weight[i][1] * q[2]);
    }

    // The cells belong to the object, so that the grass turns with it: u and v are x and z before it was turned
    const float c = turn[0], s = turn[1];
    float flat[4][2]; // The corners and the camera
    for (int i = 0; i < 4; i++) {
        const float *q = i < 3 ? p[i] : view.camera;
        float x = q[0] - origin[0], z = q[2] - origin[2];
        flat[i][0] = c * x - s * z;
        flat[i][1] = s * x + c * z;
    }

    const float cell = view.cell, side = cell * BLOCK;

    // Populate CPU cache for static world triangles that fit comfortably in the pool
    if (is_static) {
        float min_x = fminf(p[0][0], fminf(p[1][0], p[2][0])), max_x = fmaxf(p[0][0], fmaxf(p[1][0], p[2][0]));
        float min_y = fminf(p[0][1], fminf(p[1][1], p[2][1])), max_y = fmaxf(p[0][1], fmaxf(p[1][1], p[2][1]));
        float min_z = fminf(p[0][2], fminf(p[1][2], p[2][2])), max_z = fmaxf(p[0][2], fmaxf(p[1][2], p[2][2]));
        float cx0 = 0.5f * (min_x + max_x), cy0 = 0.5f * (min_y + max_y), cz0 = 0.5f * (min_z + max_z);
        float rx = 0.5f * (max_x - min_x), ry = 0.5f * (max_y - min_y), rz = 0.5f * (max_z - min_z);
        float tri_radius = sqrtf(rx * rx + ry * ry + rz * rz) + 30.0f;
        float tri_center[3] = { cx0, cy0, cz0 };
        float cdx = cx0 - view.camera[0], cdy = cy0 - view.camera[1], cdz = cz0 - view.camera[2];
        if (sqrtf(cdx * cdx + cdy * cdy + cdz * cdz) - tri_radius > view.range || !in_view(tri_center, tri_radius)) {
            return tufts;
        }
        int ix0 = (int) floorf(min_x / cell), ix1 = (int) floorf(max_x / cell);
        int iz0 = (int) floorf(min_z / cell), iz1 = (int) floorf(max_z / cell);
        if ((ix1 - ix0 + 1) <= 128 && (iz1 - iz0 + 1) <= 128 && (ix1 - ix0 + 1) * (iz1 - iz0 + 1) <= 4096) {
            if (sCachePool == NULL) {
                sCachePool = malloc(CACHE_POOL_SIZE * sizeof(*sCachePool));
            }
            if (sCachePool != NULL) {
                if (sCacheUsed + CACHE_MAX_PER_TRI > CACHE_POOL_SIZE) {
                    sCacheUsed = 0;
                    if (++sCacheGen == 0) {
                        memset(sCache, 0, sizeof(sCache));
                        sCacheGen = 1;
                    }
                }
                uint32_t offset = sCacheUsed;
                uint16_t generated = 0;
                bool overflow = false;
                for (int cz = iz0; cz <= iz1 && !overflow; cz++) {
                    uint32_t row = scramble((uint32_t) cz * 0x9E3779B1u);
                    for (int cx = ix0; cx <= ix1; cx++) {
                        uint32_t random = scramble(row + (uint32_t) cx * 0x85EBCA77u);
                        uint32_t place = scramble(random + 0x5BD1E995u);
                        float x = (cx + (place & 0xFFFF) / 65536.0f) * cell;
                        float z = (cz + (place >> 16) / 65536.0f) * cell;
                        float w[3];
                        for (int i = 0; i < 3; i++) {
                            w[i] = weight[i][0] * x + weight[i][1] * z + weight[i][2];
                        }
                        if (w[0] < 0.0f || w[1] < 0.0f || w[2] < 0.0f) {
                            continue;
                        }
                        if (generated >= CACHE_MAX_PER_TRI) {
                            overflow = true;
                            break;
                        }
                        struct GrassTuft *t = &sCachePool[offset + generated++];
                        t->position[0] = x;
                        t->position[1] = p[0][1] + slope_x * (x - p[0][0]) + slope_z * (z - p[0][2]);
                        t->position[2] = z;
                        t->rank = random & 0xFFFF;
                        t->random = random >> 16;
                        for (int i = 0; i < 4; i++) {
                            t->shade[i] = to_byte(w[0] * shades[0][i] + w[1] * shades[1][i] + w[2] * shades[2][i]);
                        }
                        t->lean[0] = (int8_t) (n[0] * up / length * 127.0f);
                        t->lean[1] = (int8_t) (n[2] * up / length * 127.0f);
                        t->lean[2] = t->lean[3] = 0;
                    }
                }
                if (!overflow) {
                    struct GrassCacheEntry *e = &sCache[slot];
                    e->gen = sCacheGen;
                    memcpy(e->p, p, sizeof(e->p));
                    memcpy(e->shades, shades, sizeof(e->shades));
                    memcpy(e->center, tri_center, sizeof(e->center));
                    e->radius = tri_radius;
                    e->steepness = steepness;
                    e->min_xz[0] = min_x;
                    e->min_xz[1] = min_z;
                    e->max_xz[0] = max_x;
                    e->max_xz[1] = max_z;
                    e->offset = offset;
                    e->count = generated;
                    sCacheUsed += generated;
                    return emit_cached_tufts(e, count);
                }
            }
        }
    }

    int first[2], last[2];
    for (int i = 0; i < 2; i++) {
        float lo = fminf(flat[0][i], fminf(flat[1][i], flat[2][i])), hi = fmaxf(flat[0][i], fmaxf(flat[1][i], flat[2][i]));
        lo = fmaxf(lo, flat[3][i] - view.range);
        hi = fminf(hi, flat[3][i] + view.range);
        if (lo > hi) {
            return tufts;
        }
        first[i] = (int) floorf(lo / side);
        last[i] = (int) floorf(hi / side);
    }

    const float around = 0.5f * side * (fabsf(c) + fabsf(s)); // Of a turned block, along x and z
    const float radius = 0.5f * side * 1.4143f * sqrtf(1.0f + steepness * steepness) + 30.0f;
    for (int bz = first[1]; bz <= last[1]; bz++) {
        for (int bx = first[0]; bx <= last[0]; bx++) {
            const float middle[2] = { (bx + 0.5f) * side, (bz + 0.5f) * side };
            float center[3] = { origin[0] + c * middle[0] + s * middle[1], 0.0f, origin[2] + c * middle[1] - s * middle[0] };
            bool outside = false;
            for (int i = 0; i < 3; i++) {
                float w = weight[i][0] * center[0] + weight[i][1] * center[2] + weight[i][2];
                outside |= w + around * (fabsf(weight[i][0]) + fabsf(weight[i][1])) < 0.0f;
            }
            if (outside) {
                continue;
            }
            center[1] = p[0][1] + slope_x * (center[0] - p[0][0]) + slope_z * (center[2] - p[0][2]);
            if (!in_view(center, radius)) {
                continue;
            }
            float dx = center[0] - view.camera[0], dy = center[1] - view.camera[1], dz = center[2] - view.camera[2];
            float nearest = sqrtf(dx * dx + dy * dy + dz * dz) - radius;
            uint32_t kept = (uint32_t) (density(nearest > 0.0f ? nearest : 0.0f) * 65535.0f);
            if (kept == 0) {
                continue;
            }

            const struct SceneShadow *shadows[MAX_SCENE_SHADOWS];
            int num_shadows = 0;
            for (int i = 0; i < gSceneEffects.num_shadows; i++) {
                const struct SceneShadow *shadow = &gSceneEffects.shadows[i];
                if (fabsf(shadow->position[0] - center[0]) < shadow->radius + around && fabsf(shadow->position[2] - center[2]) < shadow->radius + around
                    && fabsf(shadow->position[1] - center[1]) < 60.0f + (shadow->radius + around) * 2.0f * steepness) {
                    shadows[num_shadows++] = shadow;
                }
            }

            for (int cz = bz * BLOCK; cz < (bz + 1) * BLOCK; cz++) {
                uint32_t row = scramble((uint32_t) cz * 0x9E3779B1u);
                for (int cx = bx * BLOCK; cx < (bx + 1) * BLOCK; cx++) {
                    uint32_t random = scramble(row + (uint32_t) cx * 0x85EBCA77u);
                    if ((random & 0xFFFF) >= kept) {
                        continue;
                    }
                    uint32_t place = scramble(random + 0x5BD1E995u);
                    float u = (cx + (place & 0xFFFF) / 65536.0f) * cell, v = (cz + (place >> 16) / 65536.0f) * cell;
                    float x = origin[0] + c * u + s * v, z = origin[2] + c * v - s * u;
                    float w[3];
                    for (int i = 0; i < 3; i++) {
                        w[i] = weight[i][0] * x + weight[i][1] * z + weight[i][2];
                    }
                    if (w[0] < 0.0f || w[1] < 0.0f || w[2] < 0.0f) {
                        continue;
                    }
                    struct GrassTuft *t = new_tuft();
                    if (t == NULL) {
                        return tufts;
                    }
                    t->position[0] = x;
                    t->position[1] = p[0][1] + slope_x * (x - p[0][0]) + slope_z * (z - p[0][2]);
                    t->position[2] = z;
                    t->rank = random & 0xFFFF;
                    t->random = random >> 16;
                    for (int i = 0; i < 4; i++) {
                        t->shade[i] = to_byte(w[0] * shades[0][i] + w[1] * shades[1][i] + w[2] * shades[2][i]);
                    }
                    t->lean[0] = (int8_t) (n[0] * up / length * 127.0f);
                    t->lean[1] = (int8_t) (n[2] * up / length * 127.0f);
                    t->lean[2] = t->lean[3] = 0;
                    if (num_shadows > 0) {
                        apply_shadows(t, shadows, num_shadows);
                    }
                }
            }
        }
    }
    *count = num_tufts;
    return tufts;
}

size_t grass_keep_meadows(size_t count) {
    static const float meadows[NUM_CASTLE_FLOWERS][3] = { CASTLE_FLOWERS }, pools[NUM_CASTLE_POOLS][3] = { CASTLE_POOLS };
    size_t kept = 0;
    for (size_t i = 0; i < count; i++) {
        const float x = tufts[i].position[0], z = tufts[i].position[2];
        float chance = 0.025f; // Scattered wildflowers outside the main flower beds
        for (int k = 0; k < NUM_CASTLE_FLOWERS; k++) {
            float dx = x - meadows[k][0], dz = z - meadows[k][1], distance = sqrtf(dx * dx + dz * dz) / meadows[k][2];
            // No round beds
            distance += 0.16f * sinf(x * 0.021f + k) + 0.14f * sinf(z * 0.027f + 2.0f * k) + 0.08f * sinf((x + z) * 0.055f);
            chance = fmaxf(chance, 0.85f * fminf(1.0f, 1.9f * (1.0f - distance)));
        }
        for (int k = 0; k < NUM_CASTLE_POOLS; k++) {
            float dx = x - pools[k][0], dz = z - pools[k][1];
            if (dx * dx + dz * dz < 1.2f * pools[k][2] * pools[k][2]) {
                chance = 0.0f;
            }
        }
        if ((scramble(tufts[i].random * 0x9E3779B1u + 77u) & 0xFFFF) < chance * 65535.0f) {
            tufts[kept++] = tufts[i];
        }
    }
    return kept;
}

size_t grass_keep_wild_details(size_t count) {
    size_t kept = 0;
    for (size_t i = 0; i < count; i++) {
        const float x = tufts[i].position[0], z = tufts[i].position[2];
        // Natural organic clusters of wildflowers on outdoor lawns
        float patch = 0.5f + 0.5f * (0.62f * sinf(x * 0.0058f + 1.3f) * cosf(z * 0.0061f - 0.7f)
                                     + 0.38f * sinf((x - z) * 0.0115f + 2.1f));
        float chance = patch > 0.56f ? 0.042f + 0.22f * (patch - 0.56f) / 0.44f : 0.024f;
        if ((scramble(tufts[i].random * 0x9E3779B1u + 131u) & 0xFFFF) < chance * 65535.0f) {
            tufts[kept++] = tufts[i];
        }
    }
    return kept;
}

size_t grass_keep_rocks(size_t count, bool castle_grounds, bool sparse_biome) {
    static const float pools[NUM_CASTLE_POOLS][3] = { CASTLE_POOLS };
    size_t kept = 0;
    for (size_t i = 0; i < count; i++) {
        const float x = tufts[i].position[0], z = tufts[i].position[2];
        // Distinct rock/pebble groupings (offset phase from bushes so rocks and bushes complement each other naturally)
        float patch = 0.5f + 0.5f * (0.60f * sinf(x * 0.0052f - 2.1f) * cosf(z * 0.0044f + 1.8f)
                                     + 0.40f * cosf((x - z) * 0.0092f - 0.6f));
        float chance = sparse_biome
            ? (patch > 0.48f ? 0.075f + 0.22f * (patch - 0.48f) / 0.52f : 0.034f)
            : (patch > 0.52f ? 0.065f + 0.20f * (patch - 0.52f) / 0.48f : 0.028f);
        if (castle_grounds) {
            for (int k = 0; k < NUM_CASTLE_POOLS; k++) {
                float dx = x - pools[k][0], dz = z - pools[k][1];
                if (dx * dx + dz * dz < 1.15f * pools[k][2] * pools[k][2]) {
                    chance = 0.0f;
                }
            }
        }
        if ((scramble(tufts[i].random * 0x9E3779B1u + 521u) & 0xFFFF) < chance * 65535.0f) {
            tufts[kept++] = tufts[i];
        }
    }
    return kept;
}

const struct GrassTuft *grass_on_side(const float origin[3], const float p[3][3], const float shades[3][4], size_t *count) {
    num_tufts = *count = 0;

    float a[3], b[3];
    for (int i = 0; i < 3; i++) {
        a[i] = p[1][i] - p[0][i];
        b[i] = p[2][i] - p[0][i];
    }
    float out[2] = { a[1] * b[2] - a[2] * b[1], a[0] * b[1] - a[1] * b[0] }, up = a[2] * b[0] - a[0] * b[2];
    float length = sqrtf(out[0] * out[0] + out[1] * out[1]);
    if (!(length > 4.0f * fabsf(up)) || length == 0.0f) {
        return tufts; // Not upright
    }
    // Only sides that face the camera are drawn
    float to_camera = (view.camera[0] - p[0][0]) * out[0] + (view.camera[2] - p[0][2]) * out[1];
    for (int i = 0; i < 2; i++) {
        out[i] /= to_camera < 0.0f ? -length : length;
    }

    // Places along the side and up
    float along[3], lo[2] = { INFINITY, INFINITY }, hi[2] = { -INFINITY, -INFINITY };
    for (int i = 0; i < 3; i++) {
        along[i] = (p[i][2] - origin[2]) * fabsf(out[0]) + (p[i][0] - origin[0]) * (out[0] > 0.0f ? -out[1] : out[1]);
        lo[0] = fminf(lo[0], along[i]), hi[0] = fmaxf(hi[0], along[i]);
        lo[1] = fminf(lo[1], p[i][1]), hi[1] = fmaxf(hi[1], p[i][1]);
    }
    float area = (along[1] - along[0]) * (p[2][1] - p[0][1]) - (along[2] - along[0]) * (p[1][1] - p[0][1]);
    if (fabsf(area) < 1.0f || hi[0] - lo[0] > 4000.0f || hi[1] - lo[1] > 400.0f) {
        return tufts;
    }
    const float cell = view.cell * 0.9f;
    int32_t seed = (int32_t) lroundf(out[0] * 50.0f) * 131 + (int32_t) lroundf(out[1] * 50.0f);
    for (int cy = (int) floorf(lo[1] / cell); cy * cell <= hi[1]; cy++) {
        uint32_t row = scramble((uint32_t) (cy + seed * 977) * 0x9E3779B1u);
        for (int cx = (int) floorf(lo[0] / cell); cx * cell <= hi[0]; cx++) {
            uint32_t random = scramble(row + (uint32_t) cx * 0x85EBCA77u), place = scramble(random + 0x5BD1E995u);
            float x = (cx + (place & 0xFFFF) / 65536.0f) * cell, y = (cy + (place >> 16) / 65536.0f) * cell;
            float w[3];
            w[1] = ((x - along[0]) * (p[2][1] - p[0][1]) - (along[2] - along[0]) * (y - p[0][1])) / area;
            w[2] = ((along[1] - along[0]) * (y - p[0][1]) - (x - along[0]) * (p[1][1] - p[0][1])) / area;
            w[0] = 1.0f - w[1] - w[2];
            if (w[0] < 0.0f || w[1] < 0.0f || w[2] < 0.0f) {
                continue;
            }
            float at[3], distance = 0.0f;
            for (int i = 0; i < 3; i++) {
                at[i] = w[0] * p[0][i] + w[1] * p[1][i] + w[2] * p[2][i];
                distance += (at[i] - view.camera[i]) * (at[i] - view.camera[i]);
            }
            if ((random & 0xFFFF) >= density(sqrtf(distance)) * 65535.0f || !in_view(at, 30.0f)) {
                continue;
            }
            struct GrassTuft *t = new_tuft();
            if (t == NULL) {
                return tufts;
            }
            float light = 0.8f + 0.35f * (y - lo[1]) / (hi[1] - lo[1]);
            for (int i = 0; i < 3; i++) {
                t->position[i] = at[i];
                t->shade[i] = to_byte(light * (w[0] * shades[0][i] + w[1] * shades[1][i] + w[2] * shades[2][i]));
            }
            t->shade[3] = to_byte(w[0] * shades[0][3] + w[1] * shades[1][3] + w[2] * shades[2][3]);
            t->rank = random & 0xFFFF;
            t->random = random >> 16;
            t->lean[0] = (int8_t) (out[0] * 0.78f * 127.0f);
            t->lean[1] = (int8_t) (out[1] * 0.78f * 127.0f);
            t->lean[2] = t->lean[3] = 0;
        }
    }
    *count = num_tufts;
    return tufts;
}
