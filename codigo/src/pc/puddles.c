#include <math.h>
#include <stdbool.h>
#include <string.h>

#include "sm64.h"
#include "game/area.h"
#include "game/level_update.h"
#include "level_table.h"
#include "configfile.h"
#include "graphics_options.h"
#include "ground.h"
#include "puddles.h"

// What follows must match hollows(), pool_at() and mud_at() in surface_source of gfx_metal.m,
// or he would get dirty where no mud is seen

static float fraction(float x) {
    return x - floorf(x);
}

static float hash(float x, float y, float z) {
    x = fraction(x * 0.1031f), y = fraction(y * 0.1030f), z = fraction(z * 0.0973f);
    float d = x * (y + 33.33f) + y * (x + 33.33f) + z * (z + 33.33f);
    return fraction((x + d + y + d) * (z + d));
}

static float noise(float x, float y, float z) {
    float ix = floorf(x), iz = floorf(z), fx = x - ix, fz = z - iz;
    fx = fx * fx * (3.0f - 2.0f * fx), fz = fz * fz * (3.0f - 2.0f * fz);
    float a = hash(ix, y, iz), b = hash(ix + 1.0f, y, iz), c = hash(ix, y, iz + 1.0f), d = hash(ix + 1.0f, y, iz + 1.0f);
    float near = a + (b - a) * fx, far = c + (d - c) * fx;
    return near + (far - near) * fz;
}

static float hollows(float x, float z) {
    if (gSceneEffects.chosen_pools) {
        static const float pools[NUM_CASTLE_POOLS][3] = { CASTLE_POOLS };
        float deepest = 0.0f, uneven = 0.11f * (noise(x / 150.0f, 11.0f, z / 150.0f) - 0.5f);
        for (int i = 0; i < NUM_CASTLE_POOLS; i++) {
            float dx = x - pools[i][0], dz = z - pools[i][1];
            deepest = fmaxf(deepest, 0.95f - 0.30f * sqrtf(dx * dx + dz * dz) / pools[i][2] + uneven);
        }
        return deepest;
    }
    return 0.62f * noise(x / 460.0f, 3.0f, z / 460.0f) + 0.28f * noise(x / 190.0f, 11.0f, z / 190.0f) + 0.10f * noise(x / 70.0f, 19.0f, z / 70.0f);
}

static float smooth_step(float lo, float hi, float x) {
    x = fminf(fmaxf((x - lo) / (hi - lo), 0.0f), 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

static bool stands(struct MarioState *m) {
    return gSceneEffects.open_sky && m->floor != NULL && m->floor->object == NULL && m->pos[1] < m->floorHeight + 20.0f && m->waterLevel < m->floorHeight;
}

float puddles_water_under(struct MarioState *m) {
    if (gSceneEffects.puddles <= 0.0f || !stands(m)) {
        return 0.0f;
    }
    float edge = 1.06f - 0.40f * gSceneEffects.puddles;
    return smooth_step(edge - 0.02f, edge + 0.02f, hollows(m->pos[0], m->pos[2])) * smooth_step(0.952f, 0.972f, m->floor->normal.y) * smooth_step(0.0f, 0.06f, gSceneEffects.puddles);
}

float puddles_mud_under(struct MarioState *m) {
    if (gSceneEffects.mud <= 0.0f || !stands(m)) {
        return 0.0f;
    }
    enum GroundKind kind = ground_at(m->pos[0], m->floorHeight, m->pos[2]);
    if (kind != GROUND_GRASS && kind != GROUND_EARTH && !(kind == GROUND_UNKNOWN && m->terrainSoundAddend >> 16 == SOUND_TERRAIN_GRASS)) {
        return 0.0f;
    }
    float edge = 1.06f - 0.44f * gSceneEffects.mud;
    return smooth_step(edge - 0.04f, edge + 0.04f, hollows(m->pos[0], m->pos[2])) * smooth_step(0.905f, 0.950f, m->floor->normal.y) * smooth_step(0.0f, 0.06f, gSceneEffects.mud);
}

static int sNextRipple;
static s16 sRippleLevel = -1, sRippleArea = -1;

void puddles_add_ripple(float x, float z, float strength) {
    if (!configPuddles || gSceneEffects.puddles <= 0.0f || strength <= 0.0f) {
        return;
    }
    struct PuddleRipple *r = &gSceneEffects.puddle_ripples[sNextRipple];
    r->x = x;
    r->z = z;
    r->age = 0.01f;
    r->strength = strength;
    sNextRipple = (sNextRipple + 1) % MAX_PUDDLE_RIPPLES;
}

void puddles_update_ripples(void) {
    if (gCurrLevelNum != sRippleLevel || gCurrAreaIndex != sRippleArea) {
        sRippleLevel = gCurrLevelNum;
        sRippleArea = gCurrAreaIndex;
        memset(gSceneEffects.puddle_ripples, 0, sizeof(gSceneEffects.puddle_ripples));
        sNextRipple = 0;
        return;
    }
    for (int i = 0; i < MAX_PUDDLE_RIPPLES; i++) {
        struct PuddleRipple *r = &gSceneEffects.puddle_ripples[i];
        if (r->strength > 0.0f) {
            r->age += 1.0f / 30.0f;
            if (r->age > 2.3f) {
                r->age = 0.0f;
                r->strength = 0.0f;
            }
        }
    }
}
