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
static s32 sGustCooldown, sGustAge, sGustDuration;
static f32 sGustPeak, sGustStrength, sGustFront;
static f32 sWindDir[2] = { 0.943858f, 0.330350f };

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

// True when a roof, porch, archway or ceiling covers this spot (such as Peach's Castle entrance and behind the door).
static bool is_sheltered(f32 x, f32 y, f32 z) {
    f32 roof;
    if (height_at(x, z, &roof) && roof > y + 180.0f) {
        return true;
    }
    struct Surface *ceil = NULL;
    f32 ceil_y = find_ceil(x, y + 30.0f, z, &ceil);
    return ceil != NULL && ceil_y > y + 10.0f && ceil_y < 19000.0f;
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
        if (is_sheltered(p[0], water + 4.0f, p[2])) {
            leaf->state = LEAF_NONE;
            seen->size = 0.0f;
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
    if (is_sheltered(p[0], height + 10.0f, p[2])) {
        leaf->state = LEAF_NONE;
        seen->size = 0.0f;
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

static s32 spawn_from_tree(struct Leaf *leaf, struct SceneLeaf *seen, const struct SceneTree *tree, f32 boost_x, f32 boost_z, f32 lift) {
    f32 *p = seen->position, height;
    f32 angle = rnd(0.0f, 6.283185f);
    f32 away = rnd(50.0f, 225.0f) * tree->scale;

    memset(leaf, 0, sizeof(*leaf));
    leaf->state = LEAF_NONE;
    leaf->size = rnd(5.2f, 9.2f);
    leaf->rate = rnd(1.0f, 1.95f);
    leaf->phase = rnd(0.0f, 100.0f);
    leaf->tilt[0] = rnd(-0.22f, 0.22f);
    leaf->tilt[1] = rnd(-0.22f, 0.22f);
    seen->color = (s32) (rnd(0.0f, 1.0f) < 0.42f ? rnd(0.0f, 2.999f) : rnd(3.0f, 6.999f));
    seen->turn[0] = rnd(0.0f, 6.283185f);
    seen->turn[1] = rnd(0.0f, 6.283185f);
    seen->turn[2] = rnd(0.0f, 6.283185f);
    seen->size = 0.0f;
    seen->lies = 0.0f;

    p[0] = tree->position[0] + away * cosf(angle);
    p[2] = tree->position[2] + away * sinf(angle);
    if (!height_at(p[0], p[2], &height)) {
        return FALSE;
    }
    p[1] = MAX(tree->position[1], height) + rnd(240.0f, 460.0f) * tree->scale;
    leaf->pushed[0] = boost_x + cosf(angle) * rnd(0.8f, 2.8f);
    leaf->pushed[1] = lift + rnd(-0.4f, 1.8f);
    leaf->pushed[2] = boost_z + sinf(angle) * rnd(0.8f, 2.8f);
    leaf->state = LEAF_FALLS;
    return TRUE;
}

static s32 find_leaf_slot(s32 limit) {
    s32 best = -1;
    s32 oldest = -1;
    for (s32 i = 0; i < limit; i++) {
        if (sLeaves[i].state == LEAF_NONE) {
            return i;
        }
        if (sLeaves[i].state == LEAF_LIES && sLeaves[i].age > oldest) {
            oldest = sLeaves[i].age;
            best = i;
        }
    }
    return best;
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
    seen->color = (s32) (rnd(0.0f, 1.0f) < 0.38f ? rnd(0.0f, 2.999f) : rnd(3.0f, 6.999f)); // Mostly dry ones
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
    f32 tree_chance = lies ? 0.55f : 0.78f;
    if (gSceneEffects.num_trees > 0 && rnd(0.0f, 1.0f) < tree_chance) {
        // Most falling leaves detach directly from nearby broadleaf tree canopies
        for (s32 tries = 0; tries < 4; tries++) {
            const struct SceneTree *tree = &gSceneEffects.trees[(s32) rnd(0.0f, gSceneEffects.num_trees - 0.01f)];
            if (tree->kind == TREE_KIND_BROADLEAF && fabsf(tree->position[0] - center[0]) < REACH && fabsf(tree->position[2] - center[2]) < REACH) {
                f32 angle = rnd(0.0f, 6.28f), away = lies ? 60.0f + 420.0f * rnd(0.0f, 1.0f) * rnd(0.0f, 1.0f) : rnd(55.0f, 230.0f);
                p[0] = tree->position[0] + away * cosf(angle) * tree->scale;
                p[2] = tree->position[2] + away * sinf(angle) * tree->scale;
                if (!lies) {
                    if (!height_at(p[0], p[2], &height)) {
                        return;
                    }
                    p[1] = MAX(tree->position[1], height) + rnd(245.0f, 465.0f) * tree->scale;
                    leaf->state = LEAF_FALLS;
                    return;
                }
                fall = rnd(260.0f, 480.0f) * tree->scale;
                break;
            }
        }
    }
    if (!height_at(p[0], p[2], &height) || fabsf(height - camPos[1]) > 1400.0f) {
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
        if (is_sheltered(p[0], p[1], p[2])) {
            return;
        }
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

// He kicks settled ground leaves up into a swirling vortex when running, diving or sliding past
static void pushed_by_player(struct Leaf *leaf, const f32 *p) {
    const struct MarioState *m = gMarioState;
    f32 dx = p[0] - m->pos[0], dz = p[2] - m->pos[2], away = sqrtf(dx * dx + dz * dz);
    f32 speed = sqrtf(m->vel[0] * m->vel[0] + m->vel[2] * m->vel[2]);

    if (away < 135.0f && speed > 3.5f && p[1] > m->pos[1] - 45.0f && p[1] < m->pos[1] + 135.0f) {
        f32 falloff = 1.0f - away / 145.0f;
        f32 k = MIN(speed / 26.0f, 1.65f) * (0.45f + 0.55f * falloff);
        f32 inv = 1.0f / MAX(away, 10.0f);
        // Outward burst + slipstream drag + swirling tangential curl
        f32 out = k * rnd(2.4f, 6.8f) * inv;
        f32 swirl = k * rnd(-3.5f, 3.5f) * inv;
        f32 with = rnd(0.14f, 0.38f);
        push(leaf, dx * out - dz * swirl + m->vel[0] * with, k * rnd(3.8f, 11.5f), dz * out + dx * swirl + m->vel[2] * with);
    }
}

void leaves_shake_trees(f32 x, f32 y, f32 z, f32 radius, s32 count) {
    if (!configWind || gSceneEffects.num_trees <= 0 || SCENE->num_leaves <= 0 || count <= 0) {
        return;
    }
    s32 limit = MIN(SCENE->num_leaves, MAX_SCENE_LEAVES);
    for (s32 t = 0; t < gSceneEffects.num_trees; t++) {
        const struct SceneTree *tree = &gSceneEffects.trees[t];
        if (tree->kind != TREE_KIND_BROADLEAF) {
            continue;
        }
        f32 dx = tree->position[0] - x, dz = tree->position[2] - z;
        f32 reach = radius * MAX(tree->scale, 0.7f);
        if (dx * dx + dz * dz > reach * reach || fabsf(tree->position[1] - y) > 520.0f * MAX(tree->scale, 1.0f)) {
            continue;
        }
        for (s32 k = 0; k < count; k++) {
            s32 slot = find_leaf_slot(limit);
            if (slot < 0) {
                return;
            }
            if (spawn_from_tree(&sLeaves[slot], &SCENE->leaf[slot], tree, sWindDir[0] * rnd(1.5f, 4.5f), sWindDir[1] * rnd(1.5f, 4.5f), rnd(0.5f, 2.5f))) {
                SCENE->leaf_last[slot] = SCENE->leaf[slot];
            }
        }
    }
}

f32 leaves_gust_strength(void) {
    return sGustStrength;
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
        sGustCooldown = 90;
        sGustAge = 0;
        sGustDuration = 0;
        sGustStrength = 0.0f;
        sGustPeak = 0.0f;
    }
    sUpdates++;
    if (blows > 0.1f) {
        sWindDir[0] = wind[0] / blows;
        sWindDir[1] = wind[2] / blows;
    }

    // Coordinated rolling wind gusts that sweep across the level, shedding leaves from canopies and lifting ground leaves together
    f32 center_proj = center[0] * sWindDir[0] + center[2] * sWindDir[1];
    if (!configWind || amount <= 0.01f || blows < 0.6f) {
        sGustStrength *= 0.90f;
        if (sGustStrength < 0.005f) {
            sGustStrength = 0.0f;
        }
        sGustDuration = 0;
    } else if (sGustDuration > 0) {
        sGustAge++;
        f32 u = (f32) sGustAge / (f32) sGustDuration;
        if (u >= 1.0f) {
            sGustDuration = 0;
            sGustStrength = 0.0f;
            sGustCooldown = (s32) rnd(120.0f, 270.0f);
        } else {
            sGustStrength = sinf(u * 3.14159265f) * sGustPeak;
            sGustFront += 14.0f + 1.8f * blows;
        }
    } else {
        sGustStrength = 0.0f;
        if (--sGustCooldown <= 0) {
            sGustDuration = (s32) rnd(85.0f, 145.0f);
            sGustAge = 0;
            sGustPeak = MIN(0.45f + 0.055f * blows + rnd(0.0f, 0.25f), 1.0f);
            sGustFront = center_proj - REACH * 0.85f;
        }
    }

    SCENE->gust = sGustStrength;
    SCENE->num_leaves = MAX(wanted, SCENE->num_leaves); // Rain makes them fewer, but not all at once
    for (s32 i = 0; i < SCENE->num_leaves; i++) {
        falling += sLeaves[i].state == LEAF_FALLS;
    }

    // When a gust sweeps past broadleaf trees, visibly shed small clusters of leaves directly from their canopies
    if (sGustStrength > 0.30f && gSceneEffects.num_trees > 0 && SCENE->num_leaves > 0 && (sUpdates % 4) == 0) {
        f32 dry = 1.0f - 0.50f * gSceneEffects.wetness;
        s32 shed_budget = (s32) (1.0f + 3.0f * sGustStrength * dry);
        for (s32 t = 0; t < gSceneEffects.num_trees && shed_budget > 0; t++) {
            const struct SceneTree *tree = &gSceneEffects.trees[t];
            if (tree->kind != TREE_KIND_BROADLEAF) {
                continue;
            }
            if (fabsf(tree->position[0] - center[0]) >= REACH || fabsf(tree->position[2] - center[2]) >= REACH) {
                continue;
            }
            f32 tproj = tree->position[0] * sWindDir[0] + tree->position[2] * sWindDir[1];
            if (fabsf(tproj - sGustFront) < 420.0f && rnd(0.0f, 1.0f) < 0.35f * sGustStrength) {
                s32 slot = find_leaf_slot(MIN(wanted, MAX_SCENE_LEAVES));
                if (slot >= 0) {
                    f32 boost = (1.6f + 0.38f * blows) * sGustStrength;
                    if (spawn_from_tree(&sLeaves[slot], &SCENE->leaf[slot], tree, sWindDir[0] * boost, sWindDir[1] * boost, rnd(0.2f, 1.6f))) {
                        SCENE->leaf_last[slot] = SCENE->leaf[slot];
                        shed_budget--;
                    }
                }
            }
        }
    }

    f32 perp_x = -sWindDir[1], perp_z = sWindDir[0];
    f32 dry_ground = 1.0f - 0.62f * gSceneEffects.wetness;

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
        f32 leaf_proj = p[0] * sWindDir[0] + p[2] * sWindDir[1];
        f32 gust_band = sGustStrength > 0.02f ? MAX(0.0f, 1.0f - fabsf(leaf_proj - sGustFront) / 360.0f) * sGustStrength : 0.0f;

        switch (leaf->state) {
            case LEAF_FALLS: {
                f32 t = leaf->phase += leaf->rate / 30.0f, height;
                f32 swirl = sinf(t * 1.4f + leaf_proj * 0.008f) * (1.2f + 2.8f * gust_band);
                f32 gust_mul = 1.0f + 1.35f * gust_band;
                flies = 1.0f;
                p[0] += wind[0] * gust_mul + 1.15f * cosf(t * 0.9f) + perp_x * swirl + leaf->pushed[0];
                p[1] += wind[1] * (1.0f - 0.45f * gust_band) + 1.05f * cosf(t * 0.63f + leaf->tilt[0] * 28.0f) + 1.35f * gust_band + leaf->pushed[1];
                p[2] += wind[2] * gust_mul - 0.88f * sinf(t * 0.7f) + perp_z * swirl + leaf->pushed[2];
                for (s32 a = 0; a < 3; a++) {
                    leaf->pushed[a] *= 0.89f;
                }
                pushed_by_player(leaf, p);
                if (is_sheltered(p[0], p[1], p[2])) {
                    leaf->state = LEAF_NONE;
                    leaf->grown = 0.0f;
                    seen->size = 0.0f;
                    SCENE->leaf_last[i].size = 0.0f;
                    continue;
                }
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
                // Coordinated gusts sweep patches of fallen leaves off the ground together in swirling waves
                if (gust_band > 0.18f && rnd(0.0f, 1.0f) < 0.045f * gust_band * dry_ground) {
                    f32 curl = sinf(leaf_proj * 0.012f + sUpdates * 0.09f) * rnd(1.0f, 3.4f) * gust_band;
                    f32 forward = (3.0f + 0.85f * blows) * gust_band * rnd(0.65f, 1.35f);
                    push(leaf, sWindDir[0] * forward + perp_x * curl, rnd(2.8f, 6.8f) * gust_band, sWindDir[1] * forward + perp_z * curl);
                } else if (rnd(0.0f, 1.0f) < 0.00035f * blows * dry_ground) {
                    push(leaf, wind[0] * rnd(0.3f, 0.85f), rnd(2.2f, 4.0f), wind[2] * rnd(0.3f, 0.85f));
                }
                break;
            case LEAF_SWIMS:
                p[0] += wind[0] * (0.06f + 0.14f * gust_band);
                p[2] += wind[2] * (0.06f + 0.14f * gust_band);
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
