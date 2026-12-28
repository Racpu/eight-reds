#include <math.h>
#include <string.h>

#include "sm64.h"
#include "engine/math_util.h"
#include "engine/surface_collision.h"
#include "game/area.h"
#include "game/ingame_menu.h"
#include "game/level_update.h"

#include "graphics_options.h"
#include "ground.h"
#include "leaves.h"
#include "particles.h"

extern s16 gMenuMode;

#define SCENE_NIGHT gSceneEffects.day.night
#define SCENE (&gSceneEffects.particles)
#define CELLS_PER_UPDATE 192 // Things move, so the heights are looked up again after a while

static struct { s16 x, z; bool known; } sCells[PARTICLE_CELLS][PARTICLE_CELLS];
static s32 sNextCell, sNextBurst;
static s16 sLevel = -1, sArea = -1;

// What rain and snow land on: the highest floor or water below a point high above the camera
static void look_up_cell(s32 x, s32 z, f32 top) {
    s32 column = x & (PARTICLE_CELLS - 1), row = z & (PARTICLE_CELLS - 1);
    struct ParticleCell *cell = &SCENE->cells[row][column];
    f32 px = (x + 0.5f) * PARTICLE_CELL_SIZE, pz = (z + 0.5f) * PARTICLE_CELL_SIZE;
    struct Surface *floor, *ceil = NULL;
    f32 height = find_floor(px, top, pz, &floor), water = find_water_level(px, pz);

    cell->slope[0] = cell->slope[1] = 0.0f;
    cell->water = 0.0f;
    if (floor == NULL) {
        height = -20000.0f;
    } else {
        if (floor->normal.y > 0.3f) {
            cell->slope[0] = -floor->normal.x / floor->normal.y;
            cell->slope[1] = -floor->normal.z / floor->normal.y;
        }
        // Covered porches, archways (such as Peach's Castle front door), tunnels and bridges stop rain/snow overhead
        f32 ceil_y = find_ceil(px, height + 60.0f, pz, &ceil);
        if (ceil != NULL && ceil_y > height + 20.0f && ceil_y < 19000.0f) {
            height = ceil_y;
            cell->slope[0] = cell->slope[1] = 0.0f;
        }
    }
    if (water > height) {
        height = water;
        cell->slope[0] = cell->slope[1] = 0.0f;
        cell->water = 1.0f;
    }
    cell->height = height;
    if (sCells[row][column].x != x || sCells[row][column].z != z) {
        SCENE->soft[row][column] = false;
    }
    sCells[row][column].x = x;
    sCells[row][column].z = z;
    sCells[row][column].known = TRUE;
}

static void update_cells(Vec3f center, f32 top) {
    s32 x0 = (s32) floorf(center[0] / PARTICLE_CELL_SIZE) - PARTICLE_CELLS / 2;
    s32 z0 = (s32) floorf(center[2] / PARTICLE_CELL_SIZE) - PARTICLE_CELLS / 2;

    for (s32 z = z0; z < z0 + PARTICLE_CELLS; z++) {
        for (s32 x = x0; x < x0 + PARTICLE_CELLS; x++) {
            s32 column = x & (PARTICLE_CELLS - 1), row = z & (PARTICLE_CELLS - 1);
            if (!sCells[row][column].known || sCells[row][column].x != x || sCells[row][column].z != z) {
                look_up_cell(x, z, top);
            }
        }
    }
    for (s32 i = 0; i < CELLS_PER_UPDATE; i++) {
        s32 column = sNextCell % PARTICLE_CELLS, row = sNextCell / PARTICLE_CELLS;
        look_up_cell(sCells[row][column].x, sCells[row][column].z, top);
        if (SCENE_NIGHT > 0.0f) {
            enum GroundKind kind = ground_at((sCells[row][column].x + 0.5f) * PARTICLE_CELL_SIZE, SCENE->cells[row][column].height,
                                             (sCells[row][column].z + 0.5f) * PARTICLE_CELL_SIZE);
            SCENE->soft[row][column] = kind == GROUND_GRASS || kind == GROUND_EARTH;
        }
        sNextCell = (sNextCell + 1) % (PARTICLE_CELLS * PARTICLE_CELLS);
    }
    SCENE->first_cell[0] = x0;
    SCENE->first_cell[1] = z0;
}

void particles_burst(s32 kind, f32 x, f32 y, f32 z, f32 strength) {
    struct ParticleBurst *burst = &SCENE->bursts[sNextBurst];

    if (!gCanDrawParticles) {
        return;
    }
    sNextBurst = (sNextBurst + 1) % MAX_PARTICLE_BURSTS;
    burst->position[0] = x;
    burst->position[1] = y;
    burst->position[2] = z;
    burst->start = SCENE->time;
    burst->strength = strength;
    burst->kind = kind;
}

static void move(s32 group, f32 x, f32 y, f32 z) {
    const f32 v[3] = { x, y, z };

    for (s32 i = 0; i < 3; i++) {
        // All boxes that the particles are in fit a whole number of times in this
        SCENE->travel[group][i] = fmodf(SCENE->travel[group][i] + v[i], PARTICLE_WRAP);
        SCENE->step[group][i] = v[i];
    }
}

void particles_update(s32 weather, f32 amount, f32 wind, f32 leaves, Vec3f camPos, Vec3f forward) {
    s32 paused = gMenuMode != MENU_MODE_NONE;

    if (gCurrLevelNum != sLevel || gCurrAreaIndex != sArea) {
        sLevel = gCurrLevelNum;
        sArea = gCurrAreaIndex;
        memset(sCells, 0, sizeof(sCells));
        for (s32 i = 0; i < MAX_PARTICLE_BURSTS; i++) {
            SCENE->bursts[i].strength = 0.0f;
        }
    }
    if (SCENE->time > 3600.0f && !paused) {
        SCENE->time -= 3600.0f;
        for (s32 i = 0; i < MAX_PARTICLE_BURSTS; i++) {
            SCENE->bursts[i].start -= 3600.0f;
        }
    }

    // Seen from below water only what is in it counts
    SCENE->water_level = find_water_level(camPos[0], camPos[2]);
    SCENE->underwater = camPos[1] < SCENE->water_level;
    SCENE->weather = SCENE->underwater ? SCENE_WEATHER_NONE : weather;
    SCENE->amount = amount;
    SCENE->leaves = SCENE->underwater ? 0.0f : leaves;
    SCENE->visible = TRUE;
    if (!configWind) {
        wind *= 0.1f;
    }

    Vec3f center;
    for (s32 i = 0; i < 3; i++) {
        center[i] = camPos[i] + forward[i] * PARTICLE_CELLS * PARTICLE_CELL_SIZE * 0.3f;
    }
    if (weather != SCENE_WEATHER_NONE || leaves > 0.0f || SCENE_NIGHT > 0.0f) { // Fireflies too
        // Start above tall roofs such as Peach's Castle spire so rain/snow/leaves never fall inside doorways
        update_cells(center, MAX(camPos[1] + 4500.0f, 12000.0f));
    }

    memset(SCENE->step, 0, sizeof(SCENE->step));
    SCENE->seconds_per_update = paused ? 0.0f : 1.0f / 30.0f;
    if (paused) {
        memcpy(SCENE->leaf_last, SCENE->leaf, sizeof(SCENE->leaf_last));
        return;
    }
    SCENE->time += 1.0f / 30.0f;
    for (s32 i = 0; i < PARTICLE_GROUPS; i++) {
        f32 k = i / (f32) (PARTICLE_GROUPS - 1); // From the slowest to the fastest
        if (SCENE->underwater) {
            // Hardly any current, and bubbles in the last groups
            f32 rise = i >= PARTICLE_GROUPS - 2 ? 3.2f + 1.6f * (i - (PARTICLE_GROUPS - 2)) : -0.10f + 0.12f * k;
            move(i, 0.35f + 0.3f * k, rise, 0.2f);
            continue;
        }
        switch (weather) {
            case SCENE_WEATHER_RAIN:
                move(i, wind * (0.85f + 0.3f * k), -(46.0f + 18.0f * k), wind * 0.35f);
                break;
            case SCENE_WEATHER_SNOW:
                move(i, wind * (0.65f + 0.55f * k), -(4.0f + 5.5f * k), wind * (0.12f + 0.3f * k));
                break;
            case SCENE_WEATHER_SAND:
                move(i, wind * (0.7f + 0.6f * k), -0.6f + 1.1f * k, wind * (0.2f + 0.2f * k));
                break;
            case SCENE_WEATHER_EMBERS:
                move(i, wind * (0.5f + 1.0f * k), 1.8f + 4.8f * k, -0.7f + 1.4f * k);
                break;
            case SCENE_WEATHER_SKY:
                move(i, wind * (0.8f + 0.4f * k), 0.0f, wind * 0.25f);
                break;
        }
    }
    {
        // Leaves and pollen, whatever the weather is
        f32 breeze = configWind ? wind : 0.4f;
        const f32 leaf[3] = { breeze * 1.25f, -2.1f, breeze * 0.42f }, pollen[3] = { breeze * 0.3f + 0.3f, -0.12f, breeze * 0.12f };
        for (s32 i = 0; i < 3; i++) {
            SCENE->pollen_travel[i] = fmodf(SCENE->pollen_travel[i] + pollen[i], PARTICLE_WRAP);
            SCENE->pollen_step[i] = pollen[i];
        }
        leaves_update(leaves, leaf, center, camPos); // Also while the camera is under water
    }
}
