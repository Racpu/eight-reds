#include <math.h>
#include <stdbool.h>
#include <string.h>

#include "sm64.h"
#include "engine/surface_collision.h"
#include "game/area.h"
#include "game/level_update.h"

#include "configfile.h"
#include "graphics_options.h"
#include "ground.h"
#include "leaves.h"

#define SCENE (&gSceneEffects.particles)
#define REACH 1700.0f       // To each side of the center. The heights are known a little further.
#define FALLING 260         // How many there are when the amount is 1
#define LYING 430
#define UPDATES_TO_GROW 24

enum LeafState { LEAF_NONE, LEAF_FALLS, LEAF_LIES, LEAF_SWIMS, LEAF_GOES };

static struct Leaf {
    u8 state;
    s32 age;        // Updates in this state
    f32 pushed[3];  // Speed that it got from the player. The air stops it soon.
    f32 grown;      // 0 to 1
    f32 size, rate, phase;
    f32 tilt[2];    // It doesn't lie quite flat
} sLeaves[MAX_SCENE_LEAVES];
static s16 sLevel = -1, sArea = -1;
static s32 sUpdates; // Since the level began

// The game's random numbers must not be disturbed, so use separate ones
static u32 sSeed = 0x2545F491;
static f32 rnd(f32 low, f32 high) {
    sSeed ^= sSeed << 13;
    sSeed ^= sSeed >> 17;
    sSeed ^= sSeed << 5;
    return low + (high - low) * ((sSeed >> 8) / 16777216.0f);
}

// Of what rain would land on. Returns false where it isn't known.
static s32 height_at(f32 x, f32 z, f32 *height) {
    s32 column = (s32) floorf(x / PARTICLE_CELL_SIZE), row = (s32) floorf(z / PARTICLE_CELL_SIZE);
    if (column < SCENE->first_cell[0] || row < SCENE->first_cell[1] || column >= SCENE->first_cell[0] + PARTICLE_CELLS
        || row >= SCENE->first_cell[1] + PARTICLE_CELLS) {
        return FALSE;
    }
    *height = SCENE->cells[row & (PARTICLE_CELLS - 1)][column & (PARTICLE_CELLS - 1)].height;
    return *height > -15000.0f;
}

// Puts a leaf on the ground or on the water if it's near it. Returns false if it still has a way to go, or can't stay there.
static s32 lay_down(struct Leaf *leaf, struct SceneLeaf *seen, f32 from) {
    f32 *p = seen->position;
    struct Surface *floor;
    f32 height = find_floor(p[0], from, p[2], &floor), water = find_water_level(p[0], p[2]);

    if (floor != NULL && water > height) {
        if (p[1] > water + 4.0f) {
            return FALSE;
        }
        p[1] = water + 4.0f;
        seen->normal[0] = seen->normal[2] = 0.0f;
        seen->normal[1] = 1.0f;
        leaf->state = LEAF_SWIMS;
        memset(leaf->pushed, 0, sizeof(leaf->pushed));
        leaf->age = 0;
        return TRUE;
    }
    if (floor == NULL || p[1] > height + 3.0f) {
        return FALSE;
    }
    if (floor->object != NULL || floor->normal.y < 0.72f) {
        leaf->state = LEAF_GOES; // It moves, or is too steep
        return FALSE;
    }
    // On top of the blades of grass, not between them
    f32 above = ground_at(p[0], height, p[2]) == GROUND_GRASS ? 10.0f : 2.5f;
    p[1] = height + above;
    seen->normal[0] = floor->normal.x;
    seen->normal[1] = floor->normal.y;
    seen->normal[2] = floor->normal.z;
    leaf->state = LEAF_LIES;
    memset(leaf->pushed, 0, sizeof(leaf->pushed));
    leaf->age = 0;
    return TRUE;
}

static void place(struct Leaf *leaf, struct SceneLeaf *seen, Vec3f center, Vec3f camPos, s32 lies) {
    f32 *p = seen->position, height;

    memset(leaf, 0, sizeof(*leaf));
    leaf->state = LEAF_NONE;
    leaf->size = rnd(5.0f, 9.0f);
    leaf->rate = rnd(1.0f, 1.9f);
    leaf->phase = rnd(0.0f, 100.0f);
    leaf->tilt[0] = rnd(-0.22f, 0.22f);
    leaf->tilt[1] = rnd(-0.22f, 0.22f);
    seen->color = (s32) (rnd(0.0f, 1.0f) < 0.35f ? rnd(0.0f, 2.999f) : rnd(3.0f, 6.999f)); // Mostly dry ones
    seen->turn[0] = rnd(0.0f, 6.28f);
    seen->turn[1] = rnd(0.0f, 6.28f);
    seen->turn[2] = rnd(0.0f, 6.28f);
    seen->size = 0.0f;
    seen->lies = lies;

    p[0] = center[0] + rnd(-REACH, REACH);
    p[2] = center[2] + rnd(-REACH, REACH);
    if (lies && rnd(0.0f, 1.0f) < 0.6f) {
        // Small ones can't be seen from far away
        f32 angle = rnd(0.0f, 6.28f), away = rnd(60.0f, 1300.0f);
        p[0] = gMarioState->pos[0] + away * cosf(angle);
        p[2] = gMarioState->pos[2] + away * sinf(angle);
    }
    f32 fall = rnd(150.0f, 900.0f);
    if (gSceneEffects.num_trees > 0 && rnd(0.0f, 1.0f) < 0.45f) {
        // Most come from the trees
        const struct SceneTree *tree = &gSceneEffects.trees[(s32) rnd(0.0f, gSceneEffects.num_trees - 0.01f)];
        if (tree->kind == TREE_KIND_BROADLEAF && fabsf(tree->position[0] - center[0]) < REACH && fabsf(tree->position[2] - center[2]) < REACH) {
            f32 angle = rnd(0.0f, 6.28f), away = lies ? 60.0f + 420.0f * rnd(0.0f, 1.0f) * rnd(0.0f, 1.0f) : rnd(60.0f, 230.0f);
            p[0] = tree->position[0] + away * cosf(angle) * tree->scale;
            p[2] = tree->position[2] + away * sinf(angle) * tree->scale;
            fall = rnd(260.0f, 480.0f) * tree->scale;
        }
    }
    if (!height_at(p[0], p[2], &height)) {
        return;
    }
    if (lies) {
        // Later on they don't grow out of the ground in front of the camera
        f32 x = p[0] - camPos[0], z = p[2] - camPos[2];
        if (sUpdates > 30 && x * x + z * z < 1000.0f * 1000.0f && x * (center[0] - camPos[0]) + z * (center[2] - camPos[2]) > 0.0f) {
            return;
        }
        p[1] = height - 200.0f; // Below it for sure
        lay_down(leaf, seen, height + 80.0f);
        if (leaf->state != LEAF_LIES) {
            leaf->state = LEAF_NONE;
        }
    } else {
        p[1] = height + fall;
        leaf->state = LEAF_FALLS;
    }
}

static void push(struct Leaf *leaf, f32 x, f32 y, f32 z) {
    f32 dry = 1.0f - 0.55f * gSceneEffects.wetness;
    if (leaf->state != LEAF_LIES && leaf->state != LEAF_FALLS) {
        return;
    }
    leaf->pushed[0] = x * dry;
    leaf->pushed[1] = y * dry;
    leaf->pushed[2] = z * dry;
    leaf->state = LEAF_FALLS;
    leaf->age = 0;
}

void leaves_push(f32 x, f32 y, f32 z, f32 radius, f32 strength) {
    for (s32 i = 0; i < SCENE->num_leaves; i++) {
        const f32 *p = SCENE->leaf[i].position;
        f32 dx = p[0] - x, dz = p[2] - z, away = sqrtf(dx * dx + dz * dz);
        if (away < radius && fabsf(p[1] - y) < 90.0f) {
            f32 k = strength * (1.0f - 0.7f * away / radius) / MAX(away, 8.0f);
            push(&sLeaves[i], dx * k * rnd(6.0f, 12.0f), strength * (1.0f - 0.6f * away / radius) * rnd(5.0f, 12.0f), dz * k * rnd(6.0f, 12.0f));
        }
    }
}

// He drags them along where he runs
static void pushed_by_player(struct Leaf *leaf, const f32 *p) {
    const struct MarioState *m = gMarioState;
    f32 dx = p[0] - m->pos[0], dz = p[2] - m->pos[2], away = sqrtf(dx * dx + dz * dz), speed = sqrtf(m->vel[0] * m->vel[0] + m->vel[2] * m->vel[2]);

    if (away < 90.0f && speed > 3.0f && p[1] > m->pos[1] - 40.0f && p[1] < m->pos[1] + 120.0f) {
        f32 k = MIN(speed / 32.0f, 1.3f), out = k * rnd(2.0f, 6.0f) / MAX(away, 10.0f), with = rnd(0.10f, 0.32f);
        push(leaf, dx * out + m->vel[0] * with, k * rnd(2.5f, 9.0f), dz * out + m->vel[2] * with);
    }
}

void leaves_update(f32 amount, const f32 *wind, Vec3f center, Vec3f camPos) {
    static const f32 densities[] = { 0.4f, 1.0f, 2.0f };
    f32 density = amount * densities[configParticles <= 2 ? configParticles : 1];
    s32 wanted = MIN((s32) (density * (FALLING + LYING)), MAX_SCENE_LEAVES), falling = 0, oldest = -1;
    f32 longest = 0.0f, blows = sqrtf(wind[0] * wind[0] + wind[2] * wind[2]);

    if (sLevel != gCurrLevelNum || sArea != gCurrAreaIndex) {
        sLevel = gCurrLevelNum;
        sArea = gCurrAreaIndex;
        memset(sLeaves, 0, sizeof(sLeaves));
        sUpdates = 0;
    }
    sUpdates++;
    SCENE->num_leaves = MAX(wanted, SCENE->num_leaves); // Rain makes them fewer, but not all at once
    for (s32 i = 0; i < SCENE->num_leaves; i++) {
        falling += sLeaves[i].state == LEAF_FALLS;
    }

    for (s32 i = 0; i < SCENE->num_leaves; i++) {
        struct Leaf *leaf = &sLeaves[i];
        struct SceneLeaf *seen = &SCENE->leaf[i];
        f32 *p = seen->position;
        if (leaf->state == LEAF_NONE) {
            if (i < wanted) {
                s32 lies = falling >= density * FALLING;
                place(leaf, seen, center, camPos, lies);
                falling += leaf->state == LEAF_FALLS;
            }
            SCENE->leaf_last[i] = *seen;
            continue;
        }
        SCENE->leaf_last[i] = *seen;
        leaf->age++;
        if (i >= wanted && leaf->state != LEAF_GOES) {
            leaf->state = LEAF_GOES;
        }

        f32 flies = 0.0f;
        switch (leaf->state) {
            case LEAF_FALLS: {
                f32 t = leaf->phase += leaf->rate / 30.0f, height;
                flies = 1.0f;
                p[0] += wind[0] + 1.02f * cosf(t * 0.9f) + leaf->pushed[0];
                p[1] += wind[1] + 0.97f * cosf(t * 0.63f + leaf->tilt[0] * 28.0f) + leaf->pushed[1];
                p[2] += wind[2] - 0.79f * sinf(t * 0.7f) + leaf->pushed[2];
                for (s32 a = 0; a < 3; a++) {
                    leaf->pushed[a] *= 0.88f;
                }
                pushed_by_player(leaf, p);
                if (!height_at(p[0], p[2], &height)) {
                    leaf->state = LEAF_GOES;
                } else if (p[1] < height + 90.0f) {
                    lay_down(leaf, seen, MIN(SCENE->leaf_last[i].position[1], p[1]) + 100.0f);
                    if (leaf->state == LEAF_FALLS && p[1] < height - 400.0f) {
                        leaf->state = LEAF_GOES;
                    }
                }
                break;
            }
            case LEAF_LIES:
                pushed_by_player(leaf, p);
                // Gusts move them now and then
                if (rnd(0.0f, 1.0f) < 0.0002f * blows) {
                    push(leaf, wind[0] * rnd(0.2f, 0.7f), rnd(2.0f, 3.5f), wind[2] * rnd(0.2f, 0.7f));
                }
                break;
            case LEAF_SWIMS:
                p[0] += wind[0] * 0.06f;
                p[2] += wind[2] * 0.06f;
                p[1] = find_water_level(p[0], p[2]) + 4.0f;
                if (leaf->age > 300) {
                    leaf->state = LEAF_GOES;
                }
                break;
        }

        f32 edge = REACH - MAX(fabsf(p[0] - center[0]), fabsf(p[2] - center[2]));
        leaf->grown += (leaf->state == LEAF_GOES ? -1.0f : 1.0f) / UPDATES_TO_GROW;
        leaf->grown = MIN(leaf->grown, 1.0f);
        if (leaf->grown <= 0.0f || edge <= 0.0f) {
            leaf->state = LEAF_NONE;
            leaf->grown = 0.0f;
        }
        seen->size = leaf->size * leaf->grown * MIN(MAX(edge, 0.0f) / 260.0f, 1.0f);

        // Turns while it falls, and settles when it is down
        seen->lies += flies > 0.0f ? -0.14f : 0.10f;
        seen->lies = MIN(MAX(seen->lies, 0.0f), 1.0f);
        f32 turns = (1.0f - seen->lies) * leaf->rate / 30.0f * (1.0f + 0.12f * fabsf(leaf->pushed[1]));
        seen->turn[0] += turns * 3.1f;
        seen->turn[1] += turns * 2.3f;
        seen->turn[2] += turns * 0.8f;
        if (leaf->state == LEAF_LIES && leaf->age == 1) {
            seen->normal[0] += leaf->tilt[0];
            seen->normal[2] += leaf->tilt[1];
        }

        if (leaf->state == LEAF_LIES) {
            // Rather one that is behind the camera
            f32 long_ago = leaf->age * ((p[0] - camPos[0]) * (center[0] - camPos[0]) + (p[2] - camPos[2]) * (center[2] - camPos[2]) < 0.0f ? 5.0f : 1.0f);
            if (long_ago > longest) {
                longest = long_ago;
                oldest = i;
            }
        }
    }
    // Others have to fall all the time, so those that have been down for the longest time make room
    if (oldest >= 0 && falling < density * FALLING * 0.97f) {
        sLeaves[oldest].state = LEAF_GOES;
    }
    while (SCENE->num_leaves > wanted && sLeaves[SCENE->num_leaves - 1].state == LEAF_NONE) {
        SCENE->num_leaves--;
    }
}
