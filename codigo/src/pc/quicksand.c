#include <math.h>
#include <stdbool.h>
#include <string.h>

#include "sm64.h"
#include "engine/surface_load.h"
#include "game/area.h"
#include "game/game_init.h"

#include "quicksand.h"

extern const u8 ssl_quicksand[], ssl_pyramid_sand[];

#define MAX_DANGEROUS 512

static struct Surface sDangerous[MAX_DANGEROUS]; // Copies, because the originals go away with the level
static s32 sNumDangerous;
static s16 sLevel = -1, sArea = -1;

// What is_dangerous said about the middle of a triangle. The same ones are drawn in each frame.
#define ANSWERS 16384 // A power of 2
static struct {
    s32 sum[3];     // Of the three corners
    u32 generation; // Of the dangerous ground. 0: nothing here yet.
    bool dangerous;
} sAnswers[ANSWERS];
static u32 sGeneration = 1;

static void add_dangerous(const struct Surface *s) {
    if (!SURFACE_IS_QUICKSAND(s->type) && s->type != SURFACE_INSTANT_MOVING_QUICKSAND) {
        return;
    }
    // Large ones are in more than one cell
    for (s32 i = 0; i < sNumDangerous; i++) {
        const struct Surface *t = &sDangerous[i];
        if (memcmp(t->vertex1, s->vertex1, sizeof(Vec3s)) == 0 && memcmp(t->vertex2, s->vertex2, sizeof(Vec3s)) == 0
            && memcmp(t->vertex3, s->vertex3, sizeof(Vec3s)) == 0) {
            return;
        }
    }
    if (sNumDangerous < MAX_DANGEROUS) {
        sDangerous[sNumDangerous++] = *s;
    }
}

// The same ground that the game itself makes the player sink in
static void find_dangerous_ground(void) {
    // Again from time to time, as the area can be drawn before its ground is loaded
    static u32 last;
    if (sLevel == gCurrLevelNum && sArea == gCurrAreaIndex && gGlobalTimer - last < (sNumDangerous > 0 ? 30u : 1u)) {
        return;
    }
    last = gGlobalTimer;
    sLevel = gCurrLevelNum;
    sArea = gCurrAreaIndex;
    static struct Surface before[MAX_DANGEROUS];
    const s32 numBefore = sNumDangerous;
    memcpy(before, sDangerous, numBefore * sizeof(before[0]));
    sNumDangerous = 0;
    for (s32 z = 0; z < NUM_CELLS; z++) {
        for (s32 x = 0; x < NUM_CELLS; x++) {
            for (const struct SurfaceNode *n = gStaticSurfacePartition[z][x][SPATIAL_PARTITION_FLOORS].next; n != NULL; n = n->next) {
                add_dangerous(n->surface);
            }
        }
    }
    if (sNumDangerous != numBefore || memcmp(before, sDangerous, numBefore * sizeof(before[0])) != 0) {
        sGeneration++; // The answers no longer count
    }
}

static bool is_dangerous(f32 x, f32 y, f32 z) {
    for (s32 i = 0; i < sNumDangerous; i++) {
        const struct Surface *s = &sDangerous[i];
        const s16 *a = s->vertex1, *b = s->vertex2, *c = s->vertex3;
        if (y < s->lowerY - 40 || y > s->upperY + 40) {
            continue;
        }
        f32 area = (f32) (b[0] - a[0]) * (c[2] - a[2]) - (f32) (c[0] - a[0]) * (b[2] - a[2]);
        if (area == 0.0f) {
            continue;
        }
        f32 v = ((x - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (z - a[2])) / area;
        f32 w = ((b[0] - a[0]) * (z - a[2]) - (x - a[0]) * (b[2] - a[2])) / area;
        if (v >= 0.0f && w >= 0.0f && v + w <= 1.0f && fabsf(a[1] + v * (b[1] - a[1]) + w * (c[1] - a[1]) - y) < 40.0f) {
            return true;
        }
    }
    return false;
}

static bool is_middle_dangerous(const int16_t *const p[3]) {
    const s32 x = p[0][0] + p[1][0] + p[2][0], y = p[0][1] + p[1][1] + p[2][1], z = p[0][2] + p[1][2] + p[2][2];
    const u32 hash = ((u32) x * 73856093u ^ (u32) y * 19349663u ^ (u32) z * 83492791u) * 2654435769u;
    const u32 i = (hash >> 16) % ANSWERS;
    if (sAnswers[i].generation != sGeneration || sAnswers[i].sum[0] != x || sAnswers[i].sum[1] != y || sAnswers[i].sum[2] != z) {
        sAnswers[i].sum[0] = x;
        sAnswers[i].sum[1] = y;
        sAnswers[i].sum[2] = z;
        sAnswers[i].generation = sGeneration;
        sAnswers[i].dangerous = is_dangerous(x / 3.0f, y / 3.0f, z / 3.0f);
    }
    return sAnswers[i].dangerous;
}

enum QuicksandKind quicksand_kind(const int16_t *const p[3], const uint8_t *texture) {
    if (gCurrLevelNum != LEVEL_SSL || gCurrentArea == NULL) {
        sLevel = -1;
        return QUICKSAND_NONE;
    }
    if (texture == ssl_quicksand || texture == ssl_pyramid_sand) {
        for (s32 i = 0; i < 3; i++) {
            if (p[i][0] == 0 && p[i][1] == -204 && p[i][2] == 0) {
                return QUICKSAND_PIT;
            }
        }
        if (texture == ssl_quicksand) {
            return QUICKSAND_SLOPE;
        }
    }
    find_dangerous_ground();
    if (sNumDangerous > 0 && is_middle_dangerous(p)) {
        return QUICKSAND_STILL;
    }
    return texture == ssl_pyramid_sand ? QUICKSAND_STREAM : QUICKSAND_NONE;
}
