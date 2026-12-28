#include <math.h>
#include <string.h>

#ifdef __APPLE__
#include <mach-o/getsect.h>
#include <mach-o/ldsyms.h>
#elif defined(_WIN32)
#include <windows.h>
#endif

#include "smooth_edges.h"

#define TABLE_SIZE 32768 // Must be a power of 2
#define MAX_FACES 10
#define EDGE_TABLE_SIZE 65536 // Same
#define MAX_EDGE_FACES 4

#define SAME 0.999f
#define SLIGHT 0.62f // Cosine of about 52 degrees

extern uint32_t gGlobalTimer;
extern int16_t gCurrLevelNum, gCurrAreaIndex;

struct Corner {
    int16_t position[3];
    uint8_t used, num_faces;
    float faces[MAX_FACES][3];
};

// The triangles on both sides
struct Edge {
    int16_t ends[2]; // Places of the corners in the table
    uint8_t used, num_faces;
    uint8_t fixed, tries;
    int beside; // Another edge that lies along this one without the same corners, plus 1
    uint32_t next_try;
    struct {
        float normal[3];
        int16_t opposite; // Corner
        const void *texture; // Like in struct SeamLook
        float color[3]; // Along this edge
    } faces[MAX_EDGE_FACES];
};

static struct Corner sTable[TABLE_SIZE];
static int sCount;
static struct Edge sEdges[EDGE_TABLE_SIZE];
static int sEdgeCount;
// The edges of what doesn't move, to look for such pairs
static struct { int16_t ends[2][3]; int edge; } sFixed[EDGE_TABLE_SIZE];
static int sFixedCount, sSearches;
static uint32_t sSearchTime;

static float dot(const float *a, const float *b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

bool smooth_edges_wanted(const void *vertices) {
#ifdef __APPLE__
    static uintptr_t first = UINTPTR_MAX, last;
    if (last == 0) {
        static const char *const segments[] = { "__TEXT", "__DATA_CONST", "__DATA" };
        for (int i = 0; i < 3; i++) {
            unsigned long size = 0;
            uintptr_t start = (uintptr_t) getsegmentdata(&_mh_execute_header, segments[i], &size);
            if (start != 0) {
                first = start < first ? start : first;
                last = start + size > last ? start + size : last;
            }
        }
    }
    return (uintptr_t) vertices >= first && (uintptr_t) vertices < last;
#elif defined(_WIN32)
    extern IMAGE_DOS_HEADER __ImageBase; // Where the program itself begins
    const uintptr_t first = (uintptr_t) &__ImageBase;
    const IMAGE_NT_HEADERS *headers = (const IMAGE_NT_HEADERS *) (first + __ImageBase.e_lfanew);
    return (uintptr_t) vertices >= first && (uintptr_t) vertices < first + headers->OptionalHeader.SizeOfImage;
#elif defined(__linux__)
    extern char __executable_start[], _end[];
    return (uintptr_t) vertices >= (uintptr_t) __executable_start && (uintptr_t) vertices < (uintptr_t) _end;
#else
    (void) vertices;
    return false;
#endif
}

static struct Corner *find_corner(const int16_t *p) {
    uint32_t hash = (uint16_t) p[0] * 73856093u ^ (uint16_t) p[1] * 19349663u ^ (uint16_t) p[2] * 83492791u;
    hash ^= hash >> 15;
    for (uint32_t i = hash & (TABLE_SIZE - 1);; i = (i + 1) & (TABLE_SIZE - 1)) {
        struct Corner *c = &sTable[i];
        if (!c->used) {
            if (sCount >= TABLE_SIZE * 3 / 4) {
                return NULL;
            }
            sCount++;
            c->used = 1;
            memcpy(c->position, p, sizeof(c->position));
            return c;
        }
        if (memcmp(c->position, p, sizeof(c->position)) == 0) {
            return c;
        }
    }
}

static bool has_face(const struct Corner *c, const float *normal) {
    for (int i = 0; i < c->num_faces; i++) {
        if (dot(c->faces[i], normal) > SAME) {
            return true;
        }
    }
    return false;
}

static struct Edge *find_edge(const struct Corner *a, const struct Corner *b, bool add) {
    int16_t p = a - sTable, q = b - sTable;
    if (p > q) {
        int16_t t = p;
        p = q, q = t;
    }
    uint32_t hash = (uint32_t) p * 73856093u ^ (uint32_t) q * 19349663u;
    hash ^= hash >> 15;
    for (uint32_t i = hash & (EDGE_TABLE_SIZE - 1);; i = (i + 1) & (EDGE_TABLE_SIZE - 1)) {
        struct Edge *e = &sEdges[i];
        if (!e->used) {
            if (!add || sEdgeCount >= EDGE_TABLE_SIZE * 3 / 4) {
                return NULL;
            }
            sEdgeCount++;
            e->used = 1;
            e->ends[0] = p, e->ends[1] = q;
            return e;
        }
        if (e->ends[0] == p && e->ends[1] == q) {
            return e;
        }
    }
}

static void remember_edge(const struct Corner *a, const struct Corner *b, const struct Corner *opposite, const float *normal, const void *texture,
                          bool fixed, const float *color_a, const float *color_b) {
    struct Edge *e = find_edge(a, b, true);
    int16_t o = opposite - sTable;
    int found;
    if (e == NULL) {
        return;
    }
    found = e->num_faces;
    for (int i = 0; i < e->num_faces; i++) {
        if (e->faces[i].opposite == o && dot(e->faces[i].normal, normal) > SAME) {
            found = i;
            break;
        }
    }
    if (found == e->num_faces) {
        if (e->num_faces == MAX_EDGE_FACES) {
            return;
        }
        memcpy(e->faces[found].normal, normal, sizeof(e->faces[0].normal));
        e->faces[found].opposite = o;
        e->faces[found].texture = NULL;
        e->num_faces++;
    }
    if (fixed && !e->fixed && sFixedCount < EDGE_TABLE_SIZE) {
        e->fixed = 1;
        memcpy(sFixed[sFixedCount].ends[0], a->position, sizeof(a->position));
        memcpy(sFixed[sFixedCount].ends[1], b->position, sizeof(b->position));
        sFixed[sFixedCount++].edge = e - sEdges;
    }
    if (texture != NULL) {
        // It can be a different one than the last time, for example at night
        e->faces[found].texture = texture;
        for (int k = 0; k < 3; k++) {
            e->faces[found].color[k] = 0.5f * (color_a[k] + color_b[k]);
        }
    }
}

// Along the surface from an edge to a point, at a right angle to the edge. Not scaled.
static void away_from_edge(const int16_t *a, const int16_t *b, const float *normal, float *out) {
    float e[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    out[0] = normal[1] * e[2] - normal[2] * e[1];
    out[1] = normal[2] * e[0] - normal[0] * e[2];
    out[2] = normal[0] * e[1] - normal[1] * e[0];
}

static float distance_along(const float *direction, const int16_t *from, const int16_t *to) {
    float d[3] = { to[0] - from[0], to[1] - from[1], to[2] - from[2] };
    return dot(direction, d);
}

// The third corner of the triangle that continues this surface on the other side of an edge, or NULL
static const struct Corner *flat_neighbor(const struct Corner *a, const struct Corner *b, const struct Corner *inside, const float *normal) {
    const struct Edge *e = find_edge(a, b, false);
    float away[3];
    if (e == NULL) {
        return NULL;
    }
    away_from_edge(a->position, b->position, normal, away);
    float side = distance_along(away, a->position, inside->position);
    for (int i = 0; i < e->num_faces; i++) {
        const struct Corner *c = &sTable[e->faces[i].opposite];
        if (dot(e->faces[i].normal, normal) > SAME && distance_along(away, a->position, c->position) * side < 0) {
            return c;
        }
    }
    return NULL;
}

// Three times 7 bits, each for a factor from 1/4 to 4, below 3 bits for how far this side reaches. As a whole number, because
// a float with any bits could be lost on the way.
static float pack_seam(const float *from, const float *to, const float *distances) {
    static const float depths[] = { 6, 12, 20, 28, 40, 56, 80 }; // The same as in seam_depth
    float depth = fmaxf(distances[0], fmaxf(distances[1], distances[2]));
    uint32_t packed = 0;
    while (packed < 7 && depth >= depths[packed]) {
        packed++;
    }
    for (int k = 0; k < 3; k++) {
        float steps = log2f(fmaxf(to[k], 0.02f) / fmaxf(from[k], 0.02f)) * 0.25f + 0.5f;
        packed = packed << 7 | (uint32_t) (fminf(fmaxf(steps, 0.01f), 1.0f) * 127.0f + 0.5f);
    }
    return packed;
}

// Parts of the levels don't always share corners: a long edge can have several short ones beside it, or there is a small gap
static struct Edge *edge_beside(struct Edge *e, const struct Corner *a, const struct Corner *b) {
    static const uint32_t waits[] = { 20, 90, 600 }; // Not everything has been drawn at first
    if (e->beside == 0 && e->fixed && e->tries < 3 && gGlobalTimer >= e->next_try) {
        if (sSearchTime != gGlobalTimer) {
            sSearchTime = gGlobalTimer;
            sSearches = 0;
        }
        if (e->next_try != 0 && sSearches++ >= 8) {
            return NULL;
        }
        if (e->next_try != 0) {
            float along[3], most = 0;
            for (int k = 0; k < 3; k++) {
                along[k] = b->position[k] - a->position[k];
            }
            float length = sqrtf(dot(along, along));
            for (int i = 0; i < sFixedCount && length > 8; i++) {
                float from[3], to[3], own[3];
                for (int k = 0; k < 3; k++) {
                    from[k] = sFixed[i].ends[0][k] - a->position[k];
                    to[k] = sFixed[i].ends[1][k] - a->position[k];
                }
                float t0 = dot(from, along) / length, t1 = dot(to, along) / length;
                float first = fmaxf(fminf(t0, t1), 0), last = fminf(fmaxf(t0, t1), length), other = 0, away = 0;
                if (last - first < fmaxf(most, 8) || &sEdges[sFixed[i].edge] == e) {
                    continue;
                }
                for (int k = 0; k < 3; k++) {
                    own[k] = to[k] - from[k];
                    other += own[k] * own[k];
                }
                float middle = ((first + last) * 0.5f - t0) / (t1 - t0);
                for (int k = 0; k < 3; k++) {
                    float d = from[k] + own[k] * middle - along[k] / length * (first + last) * 0.5f;
                    away += d * d;
                }
                if (away < 24 * 24 && fabsf(t1 - t0) > 0.985f * sqrtf(other) && last - first > 0.4f * fminf(length, fabsf(t1 - t0))) {
                    most = last - first;
                    e->beside = sFixed[i].edge + 1;
                }
            }
            e->tries++;
        }
        e->next_try = gGlobalTimer + waits[e->tries < 3 ? e->tries : 2];
    }
    return e->beside != 0 ? &sEdges[e->beside - 1] : NULL;
}

// Whether another texture, or the same one at another angle, begins behind an edge. Sets the seam.
static bool find_seam(const struct Corner *a, const struct Corner *b, const struct Corner *inside, const float *normal, const float *away,
                      const float *distances, const void *texture, float *seam) {
    struct Edge *e = texture != NULL ? find_edge(a, b, false) : NULL;
    const float *own = NULL, *others[MAX_EDGE_FACES], *other = NULL;
    int16_t in = inside - sTable;
    int count = 0;
    float least = 0;
    for (int i = 0; e != NULL && i < e->num_faces; i++) {
        float angle = dot(e->faces[i].normal, normal);
        if (e->faces[i].texture == NULL) {
            continue;
        }
        if (angle > SAME && e->faces[i].opposite == in) {
            own = e->faces[i].texture == texture ? e->faces[i].color : NULL;
        } else if (angle > -0.5f && (angle <= SAME || distance_along(away, a->position, sTable[e->faces[i].opposite].position) < 0)
                   && (e->faces[i].texture != texture || angle <= SLIGHT)) {
            others[count++] = e->faces[i].color;
        }
    }
    if (own == NULL) {
        return false;
    }
    if (count == 0 && e->num_faces == 1) {
        const struct Edge *beside = edge_beside(e, a, b);
        for (int i = 0; beside != NULL && i < beside->num_faces; i++) {
            float angle = dot(beside->faces[i].normal, normal);
            if (beside->faces[i].texture != NULL && angle > -0.5f && (beside->faces[i].texture != texture || angle <= SLIGHT)
                && (angle <= SAME || distance_along(away, a->position, sTable[beside->faces[i].opposite].position) < 0)) {
                others[count++] = beside->faces[i].color;
            }
        }
    }
    // Of several faces some are hidden inside others. The most similar one does the least harm.
    for (int i = 0; i < count; i++) {
        const float *c = others[i];
        float d = fabsf(c[0] - own[0]) + fabsf(c[1] - own[1]) + fabsf(c[2] - own[2]);
        if (other == NULL || d < least) {
            other = c;
            least = d;
        }
    }
    if (other == NULL) {
        return false;
    }
    *seam = pack_seam(own, other, distances);
    return true;
}

// How far the corners of the triangle are from an edge. Returns false if they are not all on the same side.
static bool measure_edge(int count, const int16_t *positions[3], const struct Corner *a, const struct Corner *b, const struct Corner *inside,
                         const float *normal, float *away, float *distances) {
    if (count == 4) {
        return false;
    }
    away_from_edge(a->position, b->position, normal, away);
    float side = distance_along(away, a->position, inside->position), length = sqrtf(dot(away, away));
    if (length < 0.001f || side == 0) {
        return false;
    }
    for (int k = 0; k < 3; k++) {
        away[k] *= (side < 0 ? -1 : 1) / length;
    }
    for (int i = 0; i < 3; i++) {
        distances[i] = distance_along(away, a->position, positions[i]);
        if (distances[i] < -0.5f) {
            return false; // Not all of the triangle is on the same side
        }
        distances[i] = fmaxf(distances[i], 0);
    }
    return true;
}

// Where another texture begins on the same plane
static void add_flat_seam(struct SmoothTriangle *out, int *count, const int16_t *positions[3], const struct Corner *a, const struct Corner *b,
                          const struct Corner *inside, const float *normal, const void *texture) {
    float away[3], distances[3];
    if (texture != NULL && measure_edge(*count, positions, a, b, inside, normal, away, distances)
        && find_seam(a, b, inside, normal, away, distances, texture, &out->seams[*count])) {
        for (int i = 0; i < 3; i++) {
            out->distances[i][*count] = distances[i];
        }
        (*count)++;
    }
}

// Adds an edge if the surface bends away behind it, another texture begins there, or a flat floor ends at a wall/cliff/slope
static void add_sharp_edge(struct SmoothTriangle *out, int *count, const int16_t *positions[3], const struct Corner *a, const struct Corner *b,
                           const struct Corner *inside, const float *normal, const void *texture) {
    float away[3], distances[3];
    if (!measure_edge(*count, positions, a, b, inside, normal, away, distances)) {
        return;
    }
    bool added = find_seam(a, b, inside, normal, away, distances, texture, &out->seams[*count]);
    for (int j = 0; j < a->num_faces; j++) {
        float angle = dot(a->faces[j], normal);
        // Not in the corner between a floor and a wall. A face at both ends of an edge most likely shares it.
        if (angle <= SLIGHT && angle > -0.5f && dot(a->faces[j], away) < 0 && has_face(b, a->faces[j])) {
            memcpy(out->neighbors[*count], a->faces[j], sizeof(out->neighbors[0]));
            added = true;
            break;
        }
    }
    bool flat_continuation = false;
    struct Edge *e = find_edge(a, b, false);
    if (e != NULL) {
        int16_t in = inside - sTable;
        for (int i = 0; i < e->num_faces; i++) {
            if (e->faces[i].opposite != in && e->faces[i].normal[1] >= 0.952f && dot(e->faces[i].normal, normal) > 0.94f
                && distance_along(away, a->position, sTable[e->faces[i].opposite].position) < 0) {
                flat_continuation = true;
                break;
            }
        }
        if (!flat_continuation && e->num_faces == 1) {
            const struct Edge *beside = edge_beside(e, a, b);
            for (int i = 0; beside != NULL && i < beside->num_faces; i++) {
                if (beside->faces[i].normal[1] >= 0.952f && dot(beside->faces[i].normal, normal) > 0.94f
                    && distance_along(away, a->position, sTable[beside->faces[i].opposite].position) < 0) {
                    flat_continuation = true;
                    break;
                }
            }
        }
    }
    bool is_boundary = !flat_continuation;
    if (is_boundary && normal[1] > 0.85f) {
        added = true;
    }
    if (added) {
        if (is_boundary) {
            out->boundary_mask += (float) (1 << *count);
        }
        for (int i = 0; i < 3; i++) {
            out->distances[i][*count] = distances[i];
        }
        (*count)++;
    }
}

void smooth_edges_triangle(const int16_t *positions[3], const float normal[3], const struct SeamLook *look, struct SmoothTriangle *out) {
    static int level = -1;
    int current = gCurrLevelNum * 256 + gCurrAreaIndex;
    struct Corner *corners[3];

    if (level != current) {
        level = current;
        memset(sTable, 0, sizeof(sTable));
        sCount = 0;
        memset(sEdges, 0, sizeof(sEdges));
        sEdgeCount = 0;
        sFixedCount = 0;
    }
    if (out != NULL) {
        for (int i = 0; i < 3; i++) {
            memcpy(out->corners[i], normal, sizeof(out->corners[i]));
        }
        memset(out->neighbors, 0, sizeof(out->neighbors));
        memset(out->distances, 0, sizeof(out->distances));
        memset(out->seams, 0, sizeof(out->seams));
        out->boundary_mask = 0.0f;
    }
    if (dot(normal, normal) < 0.5f) {
        return; // No area
    }
    for (int i = 0; i < 3; i++) {
        struct Corner *c = corners[i] = find_corner(positions[i]);
        if (c == NULL) {
            return;
        }
        if (c->num_faces < MAX_FACES && !has_face(c, normal)) {
            memcpy(c->faces[c->num_faces++], normal, sizeof(c->faces[0]));
        }
    }
    for (int i = 0; i < 3; i++) {
        int j = (i + 1) % 3, k = (i + 2) % 3;
        remember_edge(corners[j], corners[k], corners[i], normal, look->texture, look->fixed, look->colors[j], look->colors[k]);
    }
    if (out == NULL) {
        return;
    }

    for (int i = 0; i < 3; i++) {
        float sum[3] = { 0, 0, 0 };
        for (int j = 0; j < corners[i]->num_faces; j++) {
            const float *face = corners[i]->faces[j];
            if (dot(face, normal) > SLIGHT) {
                for (int k = 0; k < 3; k++) {
                    sum[k] += face[k];
                }
            }
        }
        float length = sqrtf(dot(sum, sum));
        for (int k = 0; k < 3 && length > 0.1f; k++) {
            out->corners[i][k] = sum[k] / length;
        }
    }

    int count = 0;
    const struct Corner *beyonds[3] = { NULL, NULL, NULL };
    // First pass: direct edges of this triangle so boundaries are never crowded out by neighbor edges
    for (int i = 0; i < 3; i++) {
        struct Corner *a = corners[(i + 1) % 3], *b = corners[(i + 2) % 3];
        beyonds[i] = flat_neighbor(a, b, corners[i], normal);
        if (beyonds[i] == NULL) {
            add_sharp_edge(out, &count, positions, a, b, corners[i], normal, look->texture);
        } else {
            add_flat_seam(out, &count, positions, a, b, corners[i], normal, look->texture);
        }
    }
    // Second pass: sharp edges of coplanar neighbor triangles (for smooth rounding and puddle setback across sliver triangles)
    for (int i = 0; i < 3; i++) {
        if (beyonds[i] != NULL) {
            struct Corner *a = corners[(i + 1) % 3], *b = corners[(i + 2) % 3];
            const struct Corner *beyond = beyonds[i];
            if (flat_neighbor(a, beyond, b, normal) == NULL) {
                add_sharp_edge(out, &count, positions, a, beyond, b, normal, look->texture);
            }
            if (flat_neighbor(b, beyond, a, normal) == NULL) {
                add_sharp_edge(out, &count, positions, b, beyond, a, normal, look->texture);
            }
        }
    }
}
