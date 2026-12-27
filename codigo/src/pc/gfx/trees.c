#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "../graphics_options.h"
#include "trees.h"

#define PI 3.14159265f

struct Vec {
    float x, y, z;
};

static struct Vec vec(float x, float y, float z) { return (struct Vec) { x, y, z }; }
static struct Vec add(struct Vec a, struct Vec b, float k) { return vec(a.x + b.x * k, a.y + b.y * k, a.z + b.z * k); }
static struct Vec sub(struct Vec a, struct Vec b) { return add(a, b, -1.0f); }
static struct Vec scaled(struct Vec a, float k) { return vec(a.x * k, a.y * k, a.z * k); }
static float dot(struct Vec a, struct Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static struct Vec cross(struct Vec a, struct Vec b) {
    return vec(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static struct Vec unit(struct Vec a) { return scaled(a, 1.0f / fmaxf(sqrtf(dot(a, a)), 1e-6f)); }
static struct Vec any_across(struct Vec a) { return unit(cross(a, fabsf(a.y) < 0.9f ? vec(0, 1, 0) : vec(1, 0, 0))); }
static float clamp01(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }
static float mixed(float a, float b, float t) { return a + (b - a) * t; }

static uint32_t sSeed;
static float rnd(void) {
    sSeed ^= sSeed << 13;
    sSeed ^= sSeed >> 17;
    sSeed ^= sSeed << 5;
    return (sSeed >> 8) / 16777216.0f;
}
static float between(float a, float b) { return a + (b - a) * rnd(); }
static struct Vec any_direction(void) {
    float y = between(-1.0f, 1.0f), a = between(0.0f, 2.0f * PI), r = sqrtf(1.0f - y * y);
    return vec(r * cosf(a), y, r * sinf(a));
}

/* Shapes */

#define MAX_VERTICES 24000
#define MAX_INDICES 60000
#define MAX_CARDS 2400

struct Card {
    uint32_t first, count; // Indices
    float rank;
};

static struct TreeMesh *sMesh;
static struct Card sCards[MAX_CARDS];
static size_t sNumCards;

static uint32_t put(struct TreeVertex v) {
    if (sMesh->num_vertices == MAX_VERTICES) {
        return 0;
    }
    sMesh->vertices[sMesh->num_vertices] = v;
    return sMesh->num_vertices++;
}
static void triangle(uint32_t a, uint32_t b, uint32_t c) {
    if (sMesh->num_indices + 3 <= MAX_INDICES) {
        sMesh->indices[sMesh->num_indices++] = a;
        sMesh->indices[sMesh->num_indices++] = b;
        sMesh->indices[sMesh->num_indices++] = c;
    }
}
static struct TreeVertex vertex(struct Vec p, struct Vec center, struct Vec normal, struct Vec face, float u, float v) {
    return (struct TreeVertex) { { p.x, p.y, p.z }, { center.x, center.y, center.z }, { normal.x, normal.y, normal.z },
                                 { face.x, face.y, face.z }, { u, v }, .open = 1.0f };
}

// How far the wind moves what is this far from the trunk
static float flex_at(struct Vec p) {
    float r = clamp01(sqrtf(p.x * p.x + p.z * p.z) / 170.0f);
    return r * (2.0f - r);
}

// A round stem along a curve with a control point
static void stem(struct Vec a, struct Vec b, struct Vec c, float r0, float r1, int rings, int sides, float flare, float open, float bark) {
    uint32_t last = 0;
    float along = 0.0f, lumps = between(0.0f, 6.0f);
    struct Vec side = any_across(sub(c, a)), before = a;
    for (int i = 0; i <= rings; i++) {
        float t = (float) i / rings;
        if (flare > 0.0f) {
            t = powf(t, 1.5f); // More detail at the roots
        }
        struct Vec p = add(add(scaled(a, (1 - t) * (1 - t)), b, 2 * t * (1 - t)), c, t * t);
        struct Vec dir = unit(add(scaled(sub(b, a), 1 - t), sub(c, b), t));
        side = unit(sub(side, scaled(dir, dot(side, dir))));
        struct Vec other = cross(dir, side);
        along += sqrtf(dot(sub(p, before), sub(p, before)));
        before = p;
        float r = mixed(r0, r1, t), root = expf(-along / 24.0f) * flare;
        for (int k = 0; k <= sides; k++) {
            float angle = 2.0f * PI * k / sides;
            float bump = 1.0f + root * (0.75f + 0.5f * sinf(angle * 5.0f + lumps)) + (flare > 0 ? 0.06f * sinf(angle * 3.0f + along * 0.03f + lumps) : 0);
            struct Vec out = add(scaled(side, cosf(angle)), other, sinf(angle));
            struct TreeVertex v = vertex(add(p, out, r * bump), p, out, out, (float) k / sides, along / bark);
            v.open = open;
            v.flex = flex_at(p);
            v.part = TREE_BARK;
            uint32_t index = put(v);
            if (i > 0 && k > 0) {
                triangle(last + k - 1, index - 1, last + k);
                triangle(last + k, index - 1, index);
            }
            if (k == sides) {
                last = index - sides;
            }
        }
    }
}

// An image of leaves that starts at p and follows dir, bending down by droop. up is the side that can be seen best.
static void card(struct Vec p, struct Vec dir, struct Vec up, float length, float width, float droop, int segments, struct Vec normal,
                 float open, float flex, float part, float dry) {
    if (sNumCards == MAX_CARDS) {
        return;
    }
    struct Vec across = unit(cross(dir, up)), center = add(p, dir, length * 0.5f);
    struct Card *c = &sCards[sNumCards++];
    float phase = rnd();
    uint32_t last = 0;
    c->rank = rnd();
    c->first = sMesh->num_indices;
    for (int i = 0; i <= segments; i++) {
        struct Vec face = unit(cross(across, dir));
        float t = (float) i / segments;
        for (int k = 0; k < 2; k++) {
            struct TreeVertex v = vertex(add(p, across, (k - 0.5f) * width), center, normal, face, k, t);
            v.open = open;
            v.flex = flex;
            v.phase = phase;
            v.part = part;
            v.rank = c->rank;
            v.dry = dry;
            uint32_t index = put(v);
            if (i > 0 && k > 0) {
                triangle(last, last + 1, index - 1);
                triangle(index - 1, last + 1, index);
            }
            if (k == 1) {
                last = index - 1;
            }
        }
        p = add(p, dir, length / segments);
        dir = unit(add(dir, vec(0, -1, 0), droop / segments));
    }
    c->count = sMesh->num_indices - c->first;
}

// Dark leaves deep inside, which are always drawn and count as wood. They close the small gaps: the sky would twinkle through them when the camera moves.
static void core(struct Vec middle, float r) {
    enum { RINGS = 6, SIDES = 9 };
    float phase = 0.5f, lumps = middle.x * 0.1f;
    uint32_t last = 0;
    for (int i = 0; i <= RINGS; i++) {
        for (int k = 0; k <= SIDES; k++) {
            float b = PI * i / RINGS, a = 2.0f * PI * k / SIDES;
            struct Vec out = vec(sinf(b) * cosf(a), cosf(b), sinf(b) * sinf(a));
            float uneven = 1.0f + 0.12f * sinf(a * 3.0f + lumps) * sinf(b * 2.0f + lumps);
            struct TreeVertex v = vertex(add(middle, out, r * uneven), middle, out, out, (float) k / SIDES, (float) i / RINGS);
            v.open = 0.24f + 0.10f * out.y;
            v.flex = flex_at(middle);
            v.phase = phase;
            v.part = TREE_CORE;
            uint32_t index = put(v);
            if (i > 0 && k > 0) {
                triangle(last + k - 1, index - 1, last + k);
                triangle(last + k, index - 1, index);
            }
            if (k == SIDES) {
                last = index - SIDES;
            }
        }
    }
}

/* An oak or a maple: a round crown of several balls of leaves, like in the original */
static void broadleaf(void) {
    const struct Vec middle = vec(0, 392, 0);
    const float rx = 166.0f, ry = 158.0f;
    enum { BALLS = 19, LEAVES = 78 };

    stem(vec(0, -14, 0), vec(between(-9, 9), 220, between(-9, 9)), vec(0, 470, 0), 18.0f, 4.0f, 16, 14, 0.85f, 0.75f, 105.0f);
    core(middle, 88.0f);
    float turn = between(0.0f, 6.0f);
    for (int i = 0; i < BALLS; i++) {
        float y = 1.0f - 2.0f * (i + 0.5f) / BALLS, r = sqrtf(1.0f - y * y), a = turn + i * 2.39996f;
        struct Vec out = unit(add(vec(r * cosf(a), y, r * sinf(a)), any_direction(), 0.24f));
        float away = between(0.56f, 0.68f), size = between(56.0f, 78.0f), shade = between(0.78f, 1.12f);
        struct Vec ball = add(middle, vec(out.x * rx, out.y * ry, out.z * rx), away);
        if (ball.y < 290.0f) {
            ball = vec(ball.x * 1.15f, between(272.0f, 305.0f), ball.z * 1.15f); // The player must see the trunk
        }

        float from = fminf(fmaxf(ball.y - between(90.0f, 150.0f), 165.0f + 5.0f * i), 420.0f);
        struct Vec start = vec(0, from, 0), knee = add(scaled(ball, 0.5f), vec(0, from, 0), 0.5f);
        knee.y -= between(-5.0f, 22.0f);
        stem(start, knee, ball, between(6.0f, 8.5f), 1.8f, 7, 7, 0.0f, 0.5f, 90.0f);
        for (int k = 0; k < 4; k++) {
            struct Vec d = unit(add(any_direction(), out, 0.8f));
            stem(add(scaled(ball, 0.85f), start, 0.15f), add(ball, d, size * 0.3f), add(ball, d, size * 0.8f), 2.0f, 0.6f, 3, 4, 0.0f, 0.5f, 60.0f);
        }
        core(add(scaled(ball, 0.93f), middle, 0.07f), size * 0.60f);
        for (int k = 0; k < LEAVES; k++) {
            struct Vec d = unit(add(any_direction(), out, 0.25f));
            struct Vec p = add(ball, d, size * between(0.45f, 1.0f));
            struct Vec e = vec((p.x - middle.x) / (rx + 8), (p.y - middle.y) / (ry + 8), (p.z - middle.z) / (rx + 8));
            float depth = sqrtf(dot(e, e));
            if (depth < 0.5f && rnd() < 0.7f) {
                continue; // Nobody sees it
            }
            // Twigs point outwards and hang a little
            struct Vec dir = unit(add(add(scaled(d, 0.55f), any_direction(), 0.75f), vec(0, -0.22f, 0), 1.0f));
            struct Vec up = unit(add(add(d, any_direction(), 0.45f), vec(0, 0.35f, 0), 1.0f));
            float length = between(40.0f, 56.0f);
            float open = shade * powf(clamp01(depth * 1.02f), 1.7f) * (0.72f + 0.28f * clamp01(d.y * 0.8f + 0.6f)) * (0.8f + 0.2f * clamp01(dot(d, out) + 0.5f));
            struct Vec normal = unit(add(add(scaled(d, 0.75f), unit(e), 0.55f), up, 0.25f));
            struct Vec foot = add(p, dir, -length * 0.5f);
            card(foot, dir, up, length, length * 0.92f, 0.25f, 1, normal, 0.2f + 0.8f * open, flex_at(p), TREE_TWIG, 0.0f);
        }
    }
}

/* A fir: whorls of branches that hang more the lower and older they are */
static void fir(void) {
    enum { WHORLS = 25 };
    stem(vec(0, -14, 0), vec(between(-3, 3), 250, between(-3, 3)), vec(0, 512, 0), 13.0f, 1.2f, 14, 10, 0.55f, 0.6f, 85.0f);
    for (int i = 0; i < WHORLS; i++) {
        float t = (float) i / (WHORLS - 1), y = 52.0f + 436.0f * powf(t, 0.94f);
        float reach = (10.0f + 122.0f * powf(1.0f - t, 0.86f)) * (1.0f + 0.09f * sinf(i * 2.6f));
        int branches = t < 0.75f ? 9 : t < 0.92f ? 7 : 5;
        float turn = i * 0.73f + between(0.0f, 0.3f);
        for (int k = 0; k < branches; k++) {
            float a = turn + 2.0f * PI * k / branches + between(-0.16f, 0.16f), length = reach * between(0.84f, 1.1f);
            float rise = mixed(-0.30f, 0.62f, t * t) + between(-0.10f, 0.10f);
            struct Vec out = vec(cosf(a), 0, sinf(a)), dir = unit(add(out, vec(0, 1, 0), rise));
            struct Vec foot = vec(0, y + between(-7.0f, 7.0f), 0), side = cross(out, vec(0, 1, 0));
            if (length > 45.0f) {
                stem(foot, add(foot, dir, length * 0.4f), add(foot, unit(add(dir, vec(0, -1, 0), 0.12f)), length * 0.8f), 2.6f, 0.5f, 3, 4, 0, 0.35f, 50.0f);
            }
            for (int j = 0; j < 3; j++) {
                // One lies flat, and two hang to both sides
                float roll = j == 0 ? 0.0f : j == 1 ? 0.95f : -0.95f;
                struct Vec up = unit(add(scaled(unit(cross(side, dir)), cosf(roll)), side, sinf(roll)));
                if (up.y < 0.0f) {
                    up = scaled(up, -1.0f);
                }
                float l = length * (j == 0 ? 1.0f : between(0.8f, 0.95f));
                struct Vec normal = unit(add(add(scaled(out, 0.75f), vec(0, 1, 0), 0.45f), up, 0.35f));
                // Darker below the branches above and close to the trunk
                card(foot, dir, up, l, fmaxf(l * (j == 0 ? 0.78f : 0.60f), 16.0f), 0.30f, 3, normal, 0.92f - 0.22f * (j != 0), flex_at(scaled(out, length * 0.6f)),
                     TREE_NEEDLES, 0.0f);
            }
        }
    }
    for (int k = 0; k < 3; k++) {
        float a = k * PI / 3.0f;
        card(vec(0, 470, 0), vec(0, 1, 0), vec(cosf(a), 0, sinf(a)), 58.0f, 30.0f, 0.0f, 1, vec(cosf(a) * 0.4f, 0.9f, sinf(a) * 0.4f), 1.0f, 0.1f, TREE_NEEDLES, 0.0f);
    }
}

static void nut(struct Vec p, float r) {
    uint32_t last = 0;
    for (int i = 0; i <= 6; i++) {
        for (int k = 0; k <= 8; k++) {
            float b = PI * i / 6, a = 2.0f * PI * k / 8;
            struct Vec out = vec(sinf(b) * cosf(a), cosf(b), sinf(b) * sinf(a));
            struct TreeVertex v = vertex(add(p, vec(out.x, out.y * 1.18f, out.z), r), p, out, out, (float) k / 8, (float) i / 6);
            v.open = 0.55f + 0.3f * (1.0f - out.y);
            v.part = TREE_NUT;
            uint32_t index = put(v);
            if (i > 0 && k > 0) {
                triangle(last + k - 1, index - 1, last + k);
                triangle(last + k, index - 1, index);
            }
            if (k == 8) {
                last = index - 8;
            }
        }
    }
}

static void frond(float a, float rise, float length, float bend, float open, float dry) {
    enum { SEGMENTS = 10 };
    struct Vec out = vec(cosf(a), 0, sinf(a)), side = vec(-sinf(a), 0, cosf(a));
    struct Vec p = add(vec(0, 438, 0), out, 5.0f);
    struct Card *c = &sCards[sNumCards++];
    float phase = rnd(), twist = between(-0.25f, 0.25f);
    uint32_t last = 0;
    c->rank = 0.0f;
    c->first = sMesh->num_indices;
    for (int i = 0; i <= SEGMENTS; i++) {
        float t = (float) i / SEGMENTS, angle = rise - bend * powf(t, 1.25f);
        struct Vec dir = add(scaled(out, cosf(angle)), vec(0, 1, 0), sinf(angle)), up = cross(side, dir);
        up = up.y < 0.0f && fabsf(angle) < PI / 2 ? scaled(up, -1.0f) : up;
        float fold = mixed(0.25f, 0.75f, t) + 0.5f * dry;
        for (int k = 0; k < 3; k++) {
            float s = k - 1.0f;
            struct Vec wing = add(scaled(side, s * cosf(fold + s * twist)), up, -fabsf(s) * sinf(fold + s * twist));
            struct Vec face = unit(add(up, side, s * 0.6f));
            struct TreeVertex v = vertex(add(p, wing, 41.0f * (1.0f - 0.4f * dry)), p, unit(add(add(face, vec(0, 1, 0), 0.4f), out, 0.3f)), face, k * 0.5f, t);
            v.open = open * (0.45f + 0.55f * clamp01(t * 3.0f));
            v.flex = t * t * (1.0f - 0.4f * dry);
            v.phase = phase;
            v.part = TREE_FROND;
            v.dry = dry;
            uint32_t index = put(v);
            if (i > 0 && k > 0) {
                triangle(last + k - 1, last + k, index - 1);
                triangle(index - 1, last + k, index);
            }
            if (k == 2) {
                last = index - 2;
            }
        }
        p = add(p, dir, length / SEGMENTS);
    }
    c->count = sMesh->num_indices - c->first;
}

static void palm(void) {
    enum { FRONDS = 22 };
    stem(vec(0, -14, 0), vec(between(-8, 8), 200, between(-8, 8)), vec(0, 440, 0), 15.0f, 9.5f, 26, 12, 0.6f, 0.9f, 62.0f);
    float turn = between(0.0f, 6.0f);
    for (int k = 0; k < 5; k++) {
        float a = turn + k * 1.3f;
        nut(vec(cosf(a) * 15.0f, 424.0f - 6.0f * (k % 2), sinf(a) * 15.0f), between(7.0f, 9.0f));
    }
    sMesh->num_wood_indices = sMesh->num_indices;
    for (int k = 0; k < FRONDS; k++) {
        float t = (float) k / (FRONDS - 1); // From the youngest to the oldest
        frond(turn + k * 2.39996f, mixed(1.25f, -0.15f, powf(t, 0.75f)) + between(-0.08f, 0.08f), between(172.0f, 200.0f) * mixed(0.72f, 1.0f, fminf(t * 3.0f, 1.0f)),
              between(1.35f, 1.75f), mixed(1.0f, 0.75f, t), t > 0.9f ? 0.35f : 0.0f);
    }
    for (int k = 0; k < 6; k++) {
        frond(turn + 0.5f + k * 1.1f, -0.75f + between(-0.15f, 0.15f), between(85.0f, 115.0f), 0.75f, 0.55f, 1.0f);
    }
}

static int by_rank(const void *a, const void *b) {
    float x = ((const struct Card *) a)->rank, y = ((const struct Card *) b)->rank;
    return (x > y) - (x < y);
}

void tree_mesh(int kind, int variant, struct TreeMesh *mesh) {
    memset(mesh, 0, sizeof(*mesh));
    mesh->vertices = calloc(MAX_VERTICES, sizeof(*mesh->vertices));
    mesh->indices = calloc(MAX_INDICES, sizeof(*mesh->indices));
    sMesh = mesh;
    sNumCards = 0;
    sSeed = 0x2545F491u + 7919u * (variant + 10 * kind);
    for (int i = 0; i < 8; i++) {
        rnd();
    }
    (kind == TREE_KIND_PALM ? palm : kind == TREE_KIND_BROADLEAF ? broadleaf : fir)();

    // The wood first, then the leaves by rank
    uint32_t *sorted = malloc(MAX_INDICES * sizeof(*sorted));
    size_t n = 0, at = 0;
    for (size_t i = 0; i < sNumCards; i++) {
        memcpy(&sorted[n], &mesh->indices[at], (sCards[i].first - at) * sizeof(*sorted));
        n += sCards[i].first - at;
        at = sCards[i].first + sCards[i].count;
    }
    memcpy(&sorted[n], &mesh->indices[at], (mesh->num_indices - at) * sizeof(*sorted));
    n += mesh->num_indices - at;
    mesh->num_wood_indices = n;
    qsort(sCards, sNumCards, sizeof(sCards[0]), by_rank);
    for (size_t i = 0; i < sNumCards; i++) {
        memcpy(&sorted[n], &mesh->indices[sCards[i].first], sCards[i].count * sizeof(*sorted));
        n += sCards[i].count;
    }
    free(mesh->indices);
    mesh->indices = sorted;
    mesh->num_indices = n;
}

/* Images. All sizes are parts of the image, and leaves grow from the bottom (v = 0) to the top. */

#define SIZE TREE_IMAGE_SIZE

struct Leaf {
    float x, y, angle; // 0 = up
    float length, width;
    float bright;
    float bend;
    int shape; // 0 = pointed leaf with veins, 1 = thin and tapered, 2 = twig
};

static void draw_leaf(uint8_t *pixels, struct Leaf l) {
    float s = sinf(l.angle), c = cosf(l.angle), reach = l.length + fabsf(l.bend) + l.width + 0.01f;
    int x0 = fmaxf((l.x - reach) * SIZE, 0), x1 = fminf((l.x + reach) * SIZE, SIZE - 1);
    int y0 = fmaxf((l.y - reach) * SIZE, 0), y1 = fminf((l.y + reach) * SIZE, SIZE - 1);
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            float dx = (x + 0.5f) / SIZE - l.x, dy = (y + 0.5f) / SIZE - l.y;
            float along = (dx * s + dy * c) / l.length, across = dx * c - dy * s;
            if (along < -0.02f || along > 1.02f) {
                continue;
            }
            float t = clamp01(along);
            across -= l.bend * t * t;
            float half = l.shape == 0 ? l.width * powf(sinf(PI * powf(t, 0.72f)), 0.85f) * (1.0f - 0.25f * t)
                       : l.shape == 1 ? l.width * (1.0f - 0.8f * t * t) : l.width * (1.0f - 0.7f * t);
            float cover = clamp01((half - fabsf(across)) * SIZE + 0.5f);
            uint8_t *p = &pixels[4 * (y * SIZE + x)];
            if (l.shape == 0 && cover == 0.0f && half > 0.004f && fabsf(across) < half + 0.02f) {
                // A soft shadow on the leaves below
                p[0] *= 1.0f - 0.35f * (1.0f - (fabsf(across) - half) / 0.02f);
            }
            if (cover <= 0.0f) {
                continue;
            }
            float bright = l.bright, through = 1.0f, k = half > 0 ? across / half : 0.0f;
            if (l.shape == 0) {
                bright *= across > 0.0f ? 1.06f : 0.86f;
                float vein = fabsf(fmodf(t * 7.0f - fabsf(k) * 1.1f + 7.0f, 1.0f) - 0.5f);
                bright *= 1.0f - 0.13f * clamp01(1.0f - vein * 7.0f);
                if (fabsf(across) < 0.0022f) {
                    bright *= 1.25f, through = 0.6f;
                }
                bright *= 0.82f + 0.18f * t;
            } else if (l.shape == 2) {
                through = 0.0f;
            }
            float snow = l.shape == 0 ? clamp01(1.15f - fabsf(k) * fabsf(k)) : clamp01(1.0f - 0.75f * t);
            float color[3] = { fminf(bright, 1.0f) * 255.0f, snow * 255.0f, through * 255.0f };
            for (int i = 0; i < 3; i++) {
                p[i] = p[i] * (1.0f - cover) + color[i] * cover;
            }
            p[3] = fmaxf(p[3], cover * 255.0f);
        }
    }
}

void tree_image(int image, uint8_t *pixels) {
    for (int i = 0; i < SIZE * SIZE; i++) {
        pixels[4 * i] = 120, pixels[4 * i + 1] = 60, pixels[4 * i + 2] = 200, pixels[4 * i + 3] = 0;
    }
    sSeed = 0x9E3779B9u + 101u * image;
    for (int i = 0; i < 8; i++) {
        rnd();
    }
    if (image == 0) {
        // A twig with smaller twigs and leaves at all of them
        const struct { float x, y, angle, length; } twigs[] = { { 0.5f, 0.0f, 0.0f, 0.74f }, { 0.5f, 0.18f, -0.85f, 0.38f }, { 0.5f, 0.27f, 0.85f, 0.38f }, { 0.5f, 0.45f, -0.7f, 0.30f }, { 0.5f, 0.52f, 0.75f, 0.27f } };
        for (int i = 0; i < 5; i++) {
            draw_leaf(pixels, (struct Leaf) { twigs[i].x, twigs[i].y, twigs[i].angle, twigs[i].length, 0.007f, 0.42f, 0.0f, 2 });
        }
        for (int pass = 0; pass < 2; pass++) {
            for (int i = 4; i >= 0; i--) {
                float s = sinf(twigs[i].angle), c = cosf(twigs[i].angle);
                int n = i == 0 ? 8 : 6;
                for (int k = 0; k < n; k++) {
                    float t = (k + 1.0f) / n, side = (k + pass) % 2 ? 1.0f : -1.0f;
                    float angle = twigs[i].angle + (k == n - 1 ? between(-0.2f, 0.2f) + pass * side * 0.6f : side * between(0.6f, 1.15f));
                    float length = between(0.155f, 0.205f) * (i == 0 ? 1.08f : 1.0f);
                    draw_leaf(pixels, (struct Leaf) { twigs[i].x + s * twigs[i].length * t, twigs[i].y + c * twigs[i].length * t, angle, length, length * 0.30f,
                                                      between(0.60f, 0.92f) * (pass ? 1.05f : 0.82f), between(-0.02f, 0.02f), 0 });
                }
            }
        }
    } else if (image == 1) {
        for (int i = -1; i < 40; i++) {
            float y = 0.02f + 0.024f * i, side = i % 2 ? 1.0f : -1.0f;
            float length = i < 0 ? 0.96f : 0.46f * powf(clamp01(1.0f - y), 0.62f) * clamp01(0.55f + y * 3.0f) * between(0.85f, 1.05f) + 0.03f, angle = i < 0 ? 0.0f : side * between(0.85f, 1.05f);
            float x = 0.5f, from = i < 0 ? 0.0f : y, bright = between(0.7f, 0.95f);
            if (from + cosf(angle) * length > 0.99f) {
                length = (0.99f - from) / cosf(angle);
            }
            draw_leaf(pixels, (struct Leaf) { x, from, angle, length, i < 0 ? 0.007f : 0.0045f, 0.38f, 0.0f, 2 });
            int needles = length / 0.0066f;
            for (int k = 1; k <= needles; k++) {
                float t = (float) k / needles;
                for (int j = 0; j < 2; j++) {
                    float a = angle + (j ? 1.0f : -1.0f) * between(0.55f, 0.95f) * (1.0f - 0.5f * t * t);
                    draw_leaf(pixels, (struct Leaf) { x + sinf(angle) * length * t, from + cosf(angle) * length * t, a, between(0.030f, 0.043f), 0.0036f,
                                                      bright * between(0.72f, 1.05f), 0.0f, 1 });
                }
            }
        }
    } else {
        for (int k = 0; k < 104; k++) {
            float t = (k / 2 + 0.6f) / 52.0f, side = k % 2 ? 1.0f : -1.0f;
            float length = 0.485f * powf(sinf(PI * clamp01(0.10f + 0.86f * t)), 0.55f), angle = side * mixed(1.25f, 0.55f, t);
            float v = 0.05f + 0.93f * t;
            length = fminf(length, 0.49f / fmaxf(fabsf(sinf(angle)), 0.1f));
            if (v + cosf(angle) * length > 0.995f) {
                length = (0.995f - v) / cosf(angle);
            }
            draw_leaf(pixels, (struct Leaf) { 0.5f, v, angle, length * between(0.93f, 1.0f), 0.0095f, between(0.62f, 0.98f), 0.0f, 1 });
        }
        draw_leaf(pixels, (struct Leaf) { 0.5f, 0.0f, 0.0f, 1.0f, 0.016f, 0.98f, 0.0f, 2 });
    }
}
