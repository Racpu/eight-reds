// Day, sunset and night, in the castle grounds and some levels in the open. Everywhere else it is always the original day.

#include <math.h>
#include <string.h>

#include "sm64.h"
#include "audio/external.h"
#include "behavior_data.h"
#include "game/area.h"
#include "game/game_init.h"
#include "game/ingame_menu.h"
#include "game/level_update.h"
#include "game/object_list_processor.h"

#include "daytime.h"
#include "graphics_options.h"
#include "particles.h"

extern s16 gMenuMode;

// A whole 24-hour day, in updates of the game: 10 real minutes (lively yet relaxed day/sunset/night rhythm)
#define DAY_LENGTH (30.0f * 60.0f * 10.0f)
// The time is from 0 to 1. The day begins at 0, and the sun is where the original light comes from at this time:
#define TIME_START 0.187f
#define TIME_SUNSET 0.655f
#define TIME_NIGHT 0.845f
#define SUN_RISES (-0.045f)
#define SUN_SETS 0.69f
#define MOON_RISES 0.70f
#define MOON_SETS 0.965f

struct DayColors {
    f32 time;
    f32 top[3], horizon[3];   // Of the sky
    f32 light[3];             // On the scene
    f32 haze[3], own_haze;    // Instead of that of the level, and how much of it
    f32 cloud[3], under[3];   // Where the sun shines on the clouds, and where it doesn't
    f32 keep, add[3];         // What becomes of the sea and the islands in the picture of the sky
    f32 night, shadow;
};

static const struct DayColors sColors[] = {
    // Day, late in the day, golden light, sunset, dusk, night, night, dawn, day
    { 0.000f, { 0.25f, 0.27f, 1.00f }, { 0.34f, 0.70f, 1.00f }, { 1.00f, 1.00f, 1.00f }, { 0.72f, 0.81f, 0.88f }, 0.0f,
      { 1.00f, 1.00f, 1.00f }, { 0.66f, 0.74f, 0.88f }, 1.00f, { 0.00f, 0.00f, 0.00f }, 0.0f, 1.0f },
    { 0.570f, { 0.25f, 0.27f, 1.00f }, { 0.34f, 0.70f, 1.00f }, { 1.00f, 1.00f, 1.00f }, { 0.72f, 0.81f, 0.88f }, 0.0f,
      { 1.00f, 1.00f, 1.00f }, { 0.66f, 0.74f, 0.88f }, 1.00f, { 0.00f, 0.00f, 0.00f }, 0.0f, 1.0f },
    { 0.600f, { 0.26f, 0.31f, 0.98f }, { 0.66f, 0.83f, 0.94f }, { 1.03f, 0.97f, 0.88f }, { 0.84f, 0.82f, 0.76f }, 0.5f,
      { 1.00f, 0.97f, 0.88f }, { 0.70f, 0.70f, 0.78f }, 0.84f, { 0.12f, 0.09f, 0.04f }, 0.0f, 1.0f },
    { 0.625f, { 0.26f, 0.36f, 0.90f }, { 0.98f, 0.78f, 0.50f }, { 1.05f, 0.90f, 0.70f }, { 0.92f, 0.76f, 0.58f }, 1.0f,
      { 1.00f, 0.90f, 0.70f }, { 0.74f, 0.62f, 0.64f }, 0.62f, { 0.30f, 0.20f, 0.07f }, 0.0f, 1.0f },
    { 0.665f, { 0.20f, 0.22f, 0.64f }, { 1.00f, 0.52f, 0.24f }, { 1.00f, 0.72f, 0.54f }, { 0.82f, 0.54f, 0.42f }, 1.0f,
      { 1.00f, 0.64f, 0.42f }, { 0.46f, 0.32f, 0.50f }, 0.45f, { 0.30f, 0.15f, 0.09f }, 0.0f, 0.9f },
    { 0.715f, { 0.06f, 0.08f, 0.32f }, { 0.52f, 0.28f, 0.42f }, { 0.58f, 0.52f, 0.76f }, { 0.34f, 0.28f, 0.42f }, 1.0f,
      { 0.52f, 0.36f, 0.50f }, { 0.20f, 0.18f, 0.36f }, 0.30f, { 0.10f, 0.06f, 0.12f }, 0.55f, 0.2f },
    { 0.765f, { 0.015f, 0.03f, 0.13f }, { 0.06f, 0.12f, 0.32f }, { 0.42f, 0.52f, 0.84f }, { 0.09f, 0.14f, 0.28f }, 1.0f,
      { 0.32f, 0.38f, 0.56f }, { 0.08f, 0.10f, 0.20f }, 0.20f, { 0.01f, 0.025f, 0.07f }, 1.0f, 0.7f },
    { 0.915f, { 0.015f, 0.03f, 0.13f }, { 0.06f, 0.12f, 0.32f }, { 0.42f, 0.52f, 0.84f }, { 0.09f, 0.14f, 0.28f }, 1.0f,
      { 0.32f, 0.38f, 0.56f }, { 0.08f, 0.10f, 0.20f }, 0.20f, { 0.01f, 0.025f, 0.07f }, 1.0f, 0.7f },
    { 0.960f, { 0.20f, 0.28f, 0.70f }, { 1.00f, 0.66f, 0.56f }, { 0.88f, 0.78f, 0.82f }, { 0.84f, 0.70f, 0.70f }, 1.0f,
      { 1.00f, 0.80f, 0.74f }, { 0.56f, 0.48f, 0.64f }, 0.52f, { 0.26f, 0.14f, 0.12f }, 0.15f, 0.2f },
    { 1.000f, { 0.25f, 0.27f, 1.00f }, { 0.34f, 0.70f, 1.00f }, { 1.00f, 1.00f, 1.00f }, { 0.72f, 0.81f, 0.88f }, 0.0f,
      { 1.00f, 1.00f, 1.00f }, { 0.66f, 0.74f, 0.88f }, 1.00f, { 0.00f, 0.00f, 0.00f }, 0.0f, 1.0f },
};

// Windows of the castle: middle, the way they face, and half of their size
static const struct SceneLamp sCastleLamps[] = {
    { { -3491, 1470, -5556 }, { -1, 0, 0 }, 160, 160, { 0 }, 0, 0 }, { { -3491, 1467, -4842 }, { -1, 0, 0 }, 160, 160, { 0 }, 0, 0 },
    { { -3491, 1470, -4122 }, { -1, 0, 0 }, 160, 160, { 0 }, 0, 0 }, { { 3493, 1469, -4841 }, { 1, 0, 0 }, 160, 160, { 0 }, 0, 0 },
    { { 3492, 1470, -4125 }, { 1, 0, 0 }, 160, 160, { 0 }, 0, 0 },   { { 3493, 1469, -5557 }, { 1, 0, 0 }, 160, 160, { 0 }, 0, 0 },
    { { -3697, 1842, -2845 }, { -0.894f, 0, 0.447f }, 154, 154, { 0 }, 0, 0 }, { { -3388, 1842, -2530 }, { -0.446f, 0, 0.895f }, 154, 154, { 0 }, 0, 0 },
    { { 3388, 1842, -2530 }, { 0.446f, 0, 0.895f }, 154, 154, { 0 }, 0, 0 },   { { 3698, 1842, -2845 }, { 0.894f, 0, 0.447f }, 154, 154, { 0 }, 0, 0 },
    { { -1788, 1897, -2576 }, { -0.197f, 0, 0.980f }, 160, 160, { 0 }, 0, 0 }, { { -1788, 1180, -2576 }, { -0.197f, 0, 0.980f }, 160, 160, { 0 }, 0, 0 },
    { { -2290, 1180, -2676 }, { -0.197f, 0, 0.980f }, 160, 160, { 0 }, 0, 0 }, { { -2290, 1897, -2676 }, { -0.197f, 0, 0.980f }, 160, 160, { 0 }, 0, 0 },
    { { 2291, 1180, -2676 }, { 0.197f, 0, 0.980f }, 160, 160, { 0 }, 0, 0 },   { { 1789, 1897, -2576 }, { 0.197f, 0, 0.980f }, 160, 160, { 0 }, 0, 0 },
    { { 2291, 1897, -2676 }, { 0.197f, 0, 0.980f }, 160, 160, { 0 }, 0, 0 },   { { 1789, 1180, -2576 }, { 0.197f, 0, 0.980f }, 160, 160, { 0 }, 0, 0 },
    { { 5, 5940, -3397 }, { 0, 0, 1 }, 153, 154, { 0 }, 0, 0 },      { { -5, 4307, -2988 }, { 0, 0, 1 }, 160, 160, { 0 }, 0, 0 },
    // The princess
    { { 0, 2604, -2037 }, { 0, 0, 1 }, 402, 402, { 0 }, 0, 0 },
};

static f32 sTime = TIME_START;

static f32 mixed(f32 a, f32 b, f32 t) {
    return a + (b - a) * t;
}

static f32 smooth(f32 from, f32 to, f32 x) {
    f32 t = (x - from) / (to - from);
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    return t * t * (3.0f - 2.0f * t);
}

static void sun_at(f32 time, f32 dir[3]) {
    f32 a = 3.14159265f * (time - SUN_RISES) / (SUN_SETS - SUN_RISES);
    dir[0] = cosf(a), dir[1] = sinf(a), dir[2] = 0.55f;
    f32 length = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    for (s32 i = 0; i < 3; i++) {
        dir[i] /= length;
    }
}

// On the other side, so that it is seen above the castle
static void moon_at(f32 time, f32 *angle, f32 *height) {
    f32 t = (time - MOON_RISES) / (MOON_SETS - MOON_RISES);
    *angle = mixed(-0.35f, -2.35f, t);
    *height = 0.62f * sinf(3.14159265f * (t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t)) - 0.12f;
}

static void direction(f32 angle, f32 height, f32 dir[3]) {
    dir[0] = cosf(angle) * cosf(height), dir[1] = sinf(height), dir[2] = sinf(angle) * cosf(height);
}

static bool has_day_and_night(void) {
    if (!gCanDrawClouds || configDaytime == 0 || gCurrentArea == NULL) {
        return false;
    }
    switch (gCurrLevelNum) {
        case LEVEL_CASTLE_GROUNDS:
        case LEVEL_RR:
        case LEVEL_TOTWC:
        case LEVEL_WMOTR:
            return true;
        case LEVEL_BOB:
        case LEVEL_WF:
        case LEVEL_JRB:
        case LEVEL_CCM: // Area 2 is the indoor slide
        case LEVEL_SL:  // Area 2 is the igloo
        case LEVEL_SSL: // Area 2 is inside the pyramid
        case LEVEL_TTM: // Area 2 is the slide
            return gCurrAreaIndex == 1;
        case LEVEL_THI: // Huge and tiny. The third one is the cave.
            return gCurrAreaIndex == 1 || gCurrAreaIndex == 2;
    }
    return false;
}

static void collect_local_lamps(struct SceneDay *day, s32 startSlot, f32 nightBoost) {
    day->num_lamps = startSlot;
    if (!gCanDrawClouds || !configBloom || gCurrentArea == NULL || gMarioState == NULL) {
        return;
    }

    // Collect live flame/torch and Amp objects in the current level
    const BehaviorScript *flame1 = segmented_to_virtual(bhvFlame);
    const BehaviorScript *flame2 = segmented_to_virtual(bhvFlameLargeBurningOut);
    const BehaviorScript *amp1 = segmented_to_virtual(bhvCirclingAmp);
    const BehaviorScript *amp2 = segmented_to_virtual(bhvHomingAmp);
    const f32 px = gMarioState->pos[0], py = gMarioState->pos[1], pz = gMarioState->pos[2];
    f32 bestDist[MAX_SCENE_LAMPS];
    for (s32 k = 0; k < startSlot; k++) {
        bestDist[k] = 0.0f;
    }
    const s32 lists[3] = { OBJ_LIST_LEVEL, OBJ_LIST_DEFAULT, OBJ_LIST_GENACTOR };

    for (s32 l = 0; l < 3; l++) {
        struct ObjectNode *head = &gObjectLists[lists[l]];
        for (struct Object *obj = (struct Object *) head->next; (struct ObjectNode *) obj != head; obj = (struct Object *) obj->header.next) {
            if (!(obj->activeFlags & ACTIVE_FLAG_ACTIVE)) {
                continue;
            }
            bool isFlame = (obj->behavior == flame1 || obj->behavior == flame2);
            bool isAmp = (obj->behavior == amp1 || obj->behavior == amp2);
            if (!isFlame && !isAmp) {
                continue;
            }
            f32 dx = obj->oPosX - px, dy = obj->oPosY - py, dz = obj->oPosZ - pz;
            f32 dist2 = dx * dx + dy * dy + dz * dz;
            if (dist2 > 4500.0f * 4500.0f) {
                continue;
            }
            s32 slot = day->num_lamps;
            if (slot == MAX_SCENE_LAMPS) {
                if (startSlot >= MAX_SCENE_LAMPS) {
                    break;
                }
                slot = startSlot;
                for (s32 k = startSlot + 1; k < MAX_SCENE_LAMPS; k++) {
                    if (bestDist[k] > bestDist[slot]) {
                        slot = k;
                    }
                }
                if (bestDist[slot] <= dist2) {
                    continue;
                }
            } else {
                day->num_lamps++;
            }
            bestDist[slot] = dist2;
            if (isAmp) {
                day->lamps[slot] = (struct SceneLamp) {
                    .position = { obj->oPosX, obj->oPosY + 25.0f, obj->oPosZ },
                    .facing = { 0.0f, 0.0f, 0.0f },
                    .half_width = 0.65f + 0.35f * nightBoost,
                    .half_height = 1.0f,
                    .color = { 0.24f, 0.72f, 1.00f },
                    .reach = 500.0f,
                    .kind = 2,
                };
            } else {
                day->lamps[slot] = (struct SceneLamp) {
                    .position = { obj->oPosX, obj->oPosY + 35.0f, obj->oPosZ },
                    .facing = { 0.0f, 0.0f, 0.0f },
                    .half_width = 16.0f,
                    .half_height = 20.0f,
                    .kind = 0,
                };
                if (configParticles > 0 && gMenuMode == MENU_MODE_NONE && dist2 < 1800.0f * 1800.0f
                    && ((gGlobalTimer + (u32) slot * 7u) % 20u) == 0u) {
                    particles_burst(BURST_ASH, obj->oPosX, obj->oPosY + 42.0f, obj->oPosZ, 0.36f);
                }
            }
        }
    }

    // Add real colored point lighting from nearby Stars and Coins (strongest at night/indoors/caves)
    if (configTreasures) {
        const struct SceneEffects *scene = &gSceneEffects;
        bool darkStage = !day->active || nightBoost > 0.25f || gCurrLevelNum == LEVEL_BBH
                         || gCurrLevelNum == LEVEL_HMC || gCurrLevelNum == LEVEL_CASTLE;
        f32 baseStr = darkStage ? (0.42f + 0.58f * nightBoost) : 0.28f;
        for (s32 i = 0; i < scene->num_treasures && day->num_lamps < MAX_SCENE_LAMPS; i++) {
            const struct SceneTreasure *tr = &scene->treasures[i];
            f32 dx = tr->position[0] - px, dy = tr->position[1] - py, dz = tr->position[2] - pz;
            f32 dist2 = dx * dx + dy * dy + dz * dz;
            bool isStar = tr->kind == 0;
            f32 maxDist = isStar ? 2600.0f : 1100.0f;
            if (dist2 > maxDist * maxDist) {
                continue;
            }
            static const f32 cols[4][3] = {
                { 0.98f, 0.76f, 0.14f }, // Star
                { 0.96f, 0.72f, 0.12f }, // Yellow coin
                { 0.14f, 0.44f, 0.96f }, // Blue coin
                { 0.92f, 0.12f, 0.08f }, // Red coin
            };
            s32 k = tr->kind >= 0 && tr->kind < 4 ? tr->kind : 0;
            day->lamps[day->num_lamps++] = (struct SceneLamp) {
                .position = { tr->position[0], tr->position[1], tr->position[2] },
                .half_width = baseStr * (isStar ? 0.92f : 0.44f),
                .half_height = isStar ? 1.0f : 0.0f,
                .color = { cols[k][0], cols[k][1], cols[k][2] },
                .reach = isStar ? 580.0f : 260.0f,
                .kind = 2,
            };
        }
    }

    // Add world-themed ambient point lighting from Peach's Castle paintings, skylight & stained glass
    if (gCurrLevelNum == LEVEL_CASTLE && day->num_lamps < MAX_SCENE_LAMPS) {
        struct CastlePaintingLight {
            s32 area;
            f32 pos[3];
            f32 col[3];
            f32 reach;
            f32 strength;
        };
        static const struct CastlePaintingLight sPaintingLights[] = {
            // Area 1: Grand Hall & Ground-Floor Painting Rooms
            { 1, { -1023.0f,  210.0f,   742.0f }, { 1.00f, 0.88f, 0.58f }, 860.0f, 0.44f }, // Central sun skylight bounce
            { 1, { -7040.0f, 1080.0f, -5830.0f }, { 1.00f, 0.64f, 0.78f }, 780.0f, 0.52f }, // Peach stained glass window
            { 1, { -5020.0f,  680.0f,  -154.0f }, { 0.36f, 0.88f, 0.46f }, 720.0f, 0.46f }, // Bob-omb Battlefield
            { 1, {   -51.0f,   70.0f, -4305.0f }, { 0.98f, 0.78f, 0.38f }, 720.0f, 0.46f }, // Whomp's Fortress
            { 1, {  4100.0f,  680.0f,  -538.0f }, { 0.18f, 0.74f, 0.98f }, 720.0f, 0.48f }, // Jolly Roger Bay
            { 1, { -2611.0f,  -30.0f, -4152.0f }, { 0.52f, 0.84f, 1.00f }, 720.0f, 0.46f }, // Cool, Cool Mountain
            // Area 2: Upper Floors
            { 2, {  -967.0f, 1580.0f,    40.0f }, { 0.24f, 0.80f, 0.96f }, 740.0f, 0.48f }, // Wet-Dry World
            { 2, { -4450.0f, 1540.0f,  2880.0f }, { 0.32f, 0.88f, 0.44f }, 680.0f, 0.44f }, // Tiny-Huge Island (Tiny)
            { 2, { -5320.0f, 2100.0f, -3040.0f }, { 0.32f, 0.88f, 0.44f }, 960.0f, 0.48f }, // Tiny-Huge Island (Huge)
            { 2, {  -547.0f, 1480.0f,  3650.0f }, { 0.48f, 0.80f, 1.00f }, 620.0f, 0.44f }, // Tall, Tall Mountain
            { 2, {     0.0f, 2900.0f,  7030.0f }, { 1.00f, 0.72f, 0.24f }, 760.0f, 0.52f }, // Tick Tock Clock
            { 2, {  2980.0f, 1740.0f,  -271.0f }, { 0.56f, 0.86f, 1.00f }, 740.0f, 0.48f }, // Snowman's Land
            // Area 3: Castle Basement
            { 3, { -1690.0f, -840.0f, -3740.0f }, { 1.00f, 0.34f, 0.10f }, 800.0f, 0.58f }, // Lethal Lava Land
            { 3, { -2410.0f, -900.0f, -1075.0f }, { 1.00f, 0.74f, 0.26f }, 760.0f, 0.50f }, // Shifting Sand Land
            { 3, {  1950.0f, -1120.0f, -2120.0f }, { 0.62f, 0.80f, 0.98f }, 820.0f, 0.50f }, // Hazy Maze Cave
            { 3, {  3250.0f, -680.0f,  1587.0f }, { 0.14f, 0.68f, 0.96f }, 840.0f, 0.52f }, // Dire, Dire Docks
        };
        for (s32 i = 0; i < (s32) ARRAY_COUNT(sPaintingLights) && day->num_lamps < MAX_SCENE_LAMPS; i++) {
            const struct CastlePaintingLight *pl = &sPaintingLights[i];
            if (pl->area != gCurrAreaIndex) {
                continue;
            }
            f32 dx = pl->pos[0] - px, dy = pl->pos[1] - py, dz = pl->pos[2] - pz;
            if (dx * dx + dy * dy + dz * dz > 3400.0f * 3400.0f) {
                continue;
            }
            day->lamps[day->num_lamps++] = (struct SceneLamp) {
                .position = { pl->pos[0], pl->pos[1], pl->pos[2] },
                .half_width = pl->strength,
                .half_height = 1.0f,
                .color = { pl->col[0], pl->col[1], pl->col[2] },
                .reach = pl->reach,
                .kind = 2,
            };
        }
    }

    // Add warm upward volcanic bounce glow in Lethal Lava Land, Fire Sea, and Bowser 2
    if ((gCurrLevelNum == LEVEL_LLL || gCurrLevelNum == LEVEL_BITFS || gCurrLevelNum == LEVEL_BOWSER_2)
        && day->num_lamps < MAX_SCENE_LAMPS) {
        f32 lavaY = gCurrLevelNum == LEVEL_BITFS ? -3020.0f : 20.0f;
        if (fabsf(py - lavaY) < 1800.0f) {
            day->lamps[day->num_lamps++] = (struct SceneLamp) {
                .position = { px, lavaY, pz },
                .facing = { 0.0f, 1.0f, 0.0f },
                .half_width = 24.0f,
                .half_height = 24.0f,
                .kind = 0,
            };
        }
    }
}

static void update_atmosphere_extras(const struct SceneDay *day) {
    // 3D "World Beyond" distant scenery biome, current level context & true 3D sea level
    gSceneEffects.vista_level = 0;
    gSceneEffects.vista_sea_y = -1200.0f;
    if (!gSceneEffects.underwater && gCurrentArea != NULL) {
        switch (gCurrLevelNum) {
            case LEVEL_CASTLE_GROUNDS:
                gSceneEffects.vista_biome = 1;
                gSceneEffects.vista_level = 1;
                gSceneEffects.vista_sea_y = -1050.0f;
                break;
            case LEVEL_BOB:
                gSceneEffects.vista_biome = gCurrAreaIndex == 1 ? 2 : 0;
                gSceneEffects.vista_level = gCurrAreaIndex == 1 ? 2 : 0;
                gSceneEffects.vista_sea_y = -480.0f;
                break;
            case LEVEL_TTM:
                gSceneEffects.vista_biome = gCurrAreaIndex == 1 ? 6 : 0;
                gSceneEffects.vista_level = gCurrAreaIndex == 1 ? 4 : 0;
                gSceneEffects.vista_sea_y = -4650.0f;
                break;
            case LEVEL_THI:
                gSceneEffects.vista_biome = (gCurrAreaIndex == 1 || gCurrAreaIndex == 2) ? 6 : 0;
                gSceneEffects.vista_level = (gCurrAreaIndex == 1 || gCurrAreaIndex == 2) ? 5 : 0;
                gSceneEffects.vista_sea_y = (gCurrAreaIndex == 2) ? -1020.0f : -3180.0f;
                break;
            case LEVEL_WF:
                gSceneEffects.vista_biome = 3;
                gSceneEffects.vista_level = 3;
                break;
            case LEVEL_RR:
            case LEVEL_TOTWC:
            case LEVEL_WMOTR:
                gSceneEffects.vista_biome = 3;
                gSceneEffects.vista_level = 8;
                break;
            case LEVEL_CCM:
                gSceneEffects.vista_biome = gCurrAreaIndex == 1 ? 4 : 0;
                gSceneEffects.vista_level = gCurrAreaIndex == 1 ? 6 : 0;
                break;
            case LEVEL_SL:
                gSceneEffects.vista_biome = gCurrAreaIndex == 1 ? 4 : 0;
                gSceneEffects.vista_level = gCurrAreaIndex == 1 ? 7 : 0;
                break;
            case LEVEL_SSL:
                gSceneEffects.vista_biome = gCurrAreaIndex == 1 ? 5 : 0;
                gSceneEffects.vista_level = gCurrAreaIndex == 1 ? 9 : 0;
                break;
            case LEVEL_BBH:
                gSceneEffects.vista_biome = 0;
                gSceneEffects.vista_level = gCurrAreaIndex == 1 ? 10 : 0;
                break;
            case LEVEL_CASTLE_COURTYARD:
                gSceneEffects.vista_biome = 0;
                gSceneEffects.vista_level = 11;
                break;
            case LEVEL_JRB:
                gSceneEffects.vista_biome = 0;
                gSceneEffects.vista_level = gCurrAreaIndex == 1 ? 12 : 0;
                break;
            case LEVEL_DDD:
                gSceneEffects.vista_biome = 0;
                gSceneEffects.vista_level = 13;
                break;
            case LEVEL_WDW:
                gSceneEffects.vista_biome = 0;
                gSceneEffects.vista_level = gCurrAreaIndex == 1 ? 14 : 0;
                break;
            case LEVEL_HMC:
                gSceneEffects.vista_biome = 0;
                gSceneEffects.vista_level = 15;
                break;
            default:
                gSceneEffects.vista_biome = 0;
                break;
        }
    } else {
        gSceneEffects.vista_biome = 0;
        // Preserve water-level context even when diving underwater so 3D fish schools keep rendering!
        if (gCurrentArea != NULL) {
            switch (gCurrLevelNum) {
                case LEVEL_CASTLE_GROUNDS: gSceneEffects.vista_level = 1; break;
                case LEVEL_THI:            gSceneEffects.vista_level = (gCurrAreaIndex == 1 || gCurrAreaIndex == 2) ? 5 : 0; break;
                case LEVEL_JRB:            gSceneEffects.vista_level = gCurrAreaIndex == 1 ? 12 : 0; break;
                case LEVEL_DDD:            gSceneEffects.vista_level = 13; break;
                case LEVEL_WDW:            gSceneEffects.vista_level = gCurrAreaIndex == 1 ? 14 : 0; break;
                case LEVEL_HMC:            gSceneEffects.vista_level = 15; break;
                default:                   break;
            }
        }
    }
    // Castle interior: Grand Hall skylight sunbeam + Stained Glass projection + polished marble reflections
    if (configBloom && gCurrLevelNum == LEVEL_CASTLE && !gSceneEffects.underwater) {
        gSceneEffects.castle_sun[0] = -1023.0f;
        gSceneEffects.castle_sun[1] = 0.0f;
        gSceneEffects.castle_sun[2] = 742.0f;
        if (gCurrAreaIndex == 1) {
            // Smoothly reflects live outside time of day: 0.90 bright day gold -> 0.75 sunset/dawn amber -> 0.58 night moonbeam
            f32 t = configDaytime == 2 ? TIME_SUNSET : configDaytime == 3 ? TIME_NIGHT : (configDaytime == 0 ? TIME_START : sTime);
            f32 dusk = smooth(0.58f, 0.65f, t) * (1.0f - smooth(0.71f, 0.77f, t))
                     + smooth(0.92f, 0.96f, t) * (1.0f - smooth(0.97f, 1.00f, t));
            f32 nightAmt = smooth(0.69f, 0.76f, t) * (1.0f - smooth(0.91f, 0.96f, t));
            f32 mood = 0.90f * (1.0f - dusk) * (1.0f - nightAmt) + 0.75f * dusk * (1.0f - nightAmt) + 0.58f * nightAmt;
            gSceneEffects.castle_sun[3] = mood;
        } else {
            // Areas 2 & 3 (Upstairs & Basement): enable glossy polished marble floor reflections without Grand Hall skylight
            gSceneEffects.castle_sun[3] = 0.20f;
        }
    } else {
        gSceneEffects.castle_sun[3] = 0.0f;
    }
    // Thermal heat haze shimmering above lava
    if ((configHaze || configBloom) && !gSceneEffects.underwater
        && (gCurrLevelNum == LEVEL_LLL || gCurrLevelNum == LEVEL_BITFS || gCurrLevelNum == LEVEL_BOWSER_2)) {
        f32 lavaY = gCurrLevelNum == LEVEL_BITFS ? -3020.0f : 20.0f;
        f32 above = gMarioState != NULL ? gMarioState->pos[1] - lavaY : 400.0f;
        f32 proximity = 1.0f - smooth(200.0f, 2400.0f, fabsf(above));
        gSceneEffects.heat_haze = 0.35f + 0.65f * proximity;
    } else {
        gSceneEffects.heat_haze = 0.0f;
    }
    // Outdoor golden atmospheric sunbeams (strongest on clear/partly cloudy days & warm sunsets)
    if (configBloom && gSceneEffects.open_sky && !gSceneEffects.underwater) {
        f32 clouds = gSceneEffects.clouds < 0.0f ? 0.0f : (gSceneEffects.clouds > 1.0f ? 1.0f : gSceneEffects.clouds);
        f32 dayVis = day->active ? (1.0f - day->night) * smooth(-0.02f, 0.14f, day->sun[1]) : 1.0f;
        f32 sunsetBoost = day->active ? (1.0f + 0.45f * smooth(0.50f, 0.15f, day->sun[1])) : 1.0f;
        gSceneEffects.god_rays = 0.55f * dayVis * sunsetBoost * (1.0f - 0.82f * clouds);
    } else {
        gSceneEffects.god_rays = 0.0f;
    }
}

void daytime_update_atmosphere(void) {
    update_atmosphere_extras(&gSceneEffects.day);
}

void daytime_get_clock_hm(s32 *outHour, s32 *outMin) {
    // Map sTime (0..1) smoothly onto an intuitive 24-hour clock matching sun/sunset/midnight/dawn phases
    static const f32 kTime[8] = { 0.000f, 0.187f, 0.322f, 0.570f, 0.655f, 0.715f, 0.845f, 1.000f };
    static const f32 kHour[8] = {  6.50f, 10.00f, 13.00f, 17.00f, 19.00f, 20.50f, 24.00f, 30.50f };
    f32 t = configDaytime == 2 ? TIME_SUNSET : configDaytime == 3 ? TIME_NIGHT : sTime;
    if (t < 0.0f) {
        t = 0.0f;
    } else if (t > 1.0f) {
        t = 1.0f;
    }
    f32 h = 12.0f;
    for (s32 i = 0; i < 7; i++) {
        if (t <= kTime[i + 1] || i == 6) {
            f32 frac = (t - kTime[i]) / (kTime[i + 1] - kTime[i]);
            if (frac < 0.0f) frac = 0.0f;
            if (frac > 1.0f) frac = 1.0f;
            h = kHour[i] + (kHour[i + 1] - kHour[i]) * frac;
            break;
        }
    }
    s32 totalMins = ((s32) (h * 60.0f + 0.5f)) % (24 * 60);
    if (totalMins < 0) {
        totalMins += 24 * 60;
    }
    if (outHour != NULL) {
        *outHour = totalMins / 60;
    }
    if (outMin != NULL) {
        *outMin = totalMins % 60;
    }
}

void daytime_reset_new_session(void) {
    sTime = TIME_START;
}

f32 daytime_get_time(void) {
    return sTime;
}

void daytime_set_time(f32 t) {
    while (t >= 1.0f) t -= 1.0f;
    while (t < 0.0f) t += 1.0f;
    sTime = t;
}

void daytime_get_phase_ahead(f32 offsetSeconds, bool *outNight, bool *outSunset) {
    f32 t = configDaytime == 2 ? TIME_SUNSET
          : configDaytime == 3 ? TIME_NIGHT
          : configDaytime == 0 ? TIME_START
          : sTime + (offsetSeconds * 30.0f) / DAY_LENGTH;
    while (t >= 1.0f) t -= 1.0f;
    while (t < 0.0f) t += 1.0f;
    bool isNight = (t > 0.715f && t < 0.945f);
    bool isSunset = !isNight && ((t >= 0.605f && t <= 0.715f) || (t >= 0.945f && t <= 0.990f));
    if (outNight != NULL) *outNight = isNight;
    if (outSunset != NULL) *outSunset = isSunset;
}

void daytime_update(void) {
    struct SceneDay *day = &gSceneEffects.day;
    // The story begins and ends by day
    bool story = gCurrCreditsEntry != NULL || (gMarioState != NULL && gMarioState->action == ACT_INTRO_CUTSCENE);

    if (gSceneEffects.bird_scare_sound) {
        gSceneEffects.bird_scare_sound = false;
        play_sound(SOUND_GENERAL_BIRDS_FLY_AWAY, gGlobalSoundSource);
    }
    // Keep the global world clock ticking continuously across ALL levels (including inside the Castle!)
    // so time never resets when entering/leaving doors, paintings or Star Select.
    if (gMenuMode == MENU_MODE_NONE && !story && gMarioObject != NULL && gCurrentArea != NULL) {
        sTime += 1.0f / DAY_LENGTH;
        if (sTime >= 1.0f) {
            sTime -= 1.0f;
        }
    }
    day->active = has_day_and_night() && !story;
    if (!day->active) {
        static const f32 usual[3] = { 0.4823f, 0.7436f, 0.4723f };
        memcpy(day->light_from, usual, sizeof(usual));
        memcpy(day->sun, usual, sizeof(usual));
        day->lean[0] = 0.42f, day->lean[1] = 0.40f;
        day->shadow = 1.0f;
        day->night = 0.0f;
        day->light[0] = day->light[1] = day->light[2] = 1.0f;
        // Subtle indoor ambient nuance inside the Castle Grand Hall synchronized with outside time of day
        if (gCurrLevelNum == LEVEL_CASTLE && gCurrAreaIndex == 1 && configDaytime != 0) {
            f32 tIn = configDaytime == 2 ? TIME_SUNSET : configDaytime == 3 ? TIME_NIGHT : sTime;
            f32 duskIn = smooth(0.58f, 0.66f, tIn) * (1.0f - smooth(0.71f, 0.77f, tIn));
            f32 nightIn = smooth(0.70f, 0.77f, tIn) * (1.0f - smooth(0.91f, 0.96f, tIn));
            day->light[0] = 1.00f + 0.05f * duskIn - 0.11f * nightIn;
            day->light[1] = 1.00f - 0.03f * duskIn - 0.08f * nightIn;
            day->light[2] = 1.00f - 0.09f * duskIn + 0.04f * nightIn;
        }
        collect_local_lamps(day, 0, 0.55f);
        update_atmosphere_extras(day);
        return;
    }

    f32 t = configDaytime == 2 ? TIME_SUNSET : configDaytime == 3 ? TIME_NIGHT : sTime;
    s32 i = 0;
    while (i < ARRAY_COUNT(sColors) - 2 && sColors[i + 1].time <= t) {
        i++;
    }
    const struct DayColors *a = &sColors[i], *b = &sColors[i + 1];
    f32 part = smooth(a->time, b->time, t);
    f32 clouds = gSceneEffects.clouds < 0.0f ? 0.0f : gSceneEffects.clouds;

    for (i = 0; i < 3; i++) {
        day->top[i] = mixed(a->top[i], b->top[i], part);
        day->horizon[i] = mixed(a->horizon[i], b->horizon[i], part);
        day->light[i] = mixed(a->light[i], b->light[i], part);
        day->haze[i] = mixed(a->haze[i], b->haze[i], part);
        day->cloud[i] = mixed(a->cloud[i], b->cloud[i], part);
        day->under[i] = mixed(a->under[i], b->under[i], part);
        day->add[i] = mixed(a->add[i], b->add[i], part);
    }
    day->own_haze = mixed(a->own_haze, b->own_haze, part);
    day->keep = mixed(a->keep, b->keep, part);
    day->night = mixed(a->night, b->night, part);
    day->shadow = mixed(a->shadow, b->shadow, part) * (1.0f - 0.35f * day->night * clouds);

    // Under rain clouds there is little left of the colors of the sunset
    f32 grey = 0.3f * day->light[0] + 0.55f * day->light[1] + 0.15f * day->light[2];
    f32 grey_add = 0.3f * day->add[0] + 0.55f * day->add[1] + 0.15f * day->add[2], grey_haze = (day->haze[0] + day->haze[1] + day->haze[2]) / 3.0f;
    f32 sunset = (1.0f - day->night) * 0.75f * clouds;
    for (i = 0; i < 3; i++) {
        day->light[i] = mixed(day->light[i], grey, sunset) * (1.0f + 0.28f * day->night * clouds); // Rain darkens the night enough
        day->add[i] = mixed(day->add[i], grey_add, sunset);
        day->haze[i] = mixed(day->haze[i], grey_haze, sunset);
    }
    day->bright = grey > 1.0f ? 1.0f : grey;

    f32 angle, height;
    // Switch to the next day's rising-east arc at deep midnight (0.85) so dawn glows smoothly in the East
    sun_at(t > 0.85f ? t - 1.0f : t, day->sun);
    moon_at(t, &angle, &height);
    direction(angle, height, day->moon);

    // The light comes from the sun, then from the moon. It goes around between them while the shadows are weak, and never
    // comes from too low, so that they don't get endless, nor from straight above.
    static const f32 set_angle = 2.636f, rise_angle = 0.506f;
    f32 lit[3];
    if (t < 0.675f || t >= 0.975f) {
        memcpy(lit, day->sun, sizeof(lit));
        lit[1] = fmaxf(lit[1], 0.0f);
    } else {
        f32 to_moon = smooth(0.675f, 0.735f, t), to_sun = smooth(0.935f, 0.975f, t);
        f32 from = mixed(set_angle, angle + 6.2831853f, to_moon);
        direction(mixed(from, rise_angle + 6.2831853f, to_sun), fmaxf(height, 0.0f) * to_moon * (1.0f - to_sun), lit);
    }
    f32 flat = sqrtf(lit[0] * lit[0] + lit[2] * lit[2]);
    f32 up = sqrtf(lit[1] * lit[1] + 0.5f * 0.5f * flat * flat); // Never lower than about 27 degrees
    f32 length = sqrtf(flat * flat + up * up);
    day->light_from[0] = lit[0] / length;
    day->light_from[1] = up / length;
    day->light_from[2] = lit[2] / length;
    // A bit shorter than they would be
    day->lean[0] = 0.65f * lit[0] / up;
    day->lean[1] = 0.65f * lit[2] / up;

    day->num_lamps = 0;
    if (gCurrLevelNum == LEVEL_CASTLE_GROUNDS && day->night > 0.0f) {
        day->num_lamps = ARRAY_COUNT(sCastleLamps);
        memcpy(day->lamps, sCastleLamps, sizeof(sCastleLamps));
    }
    collect_local_lamps(day, day->num_lamps, day->night);
    update_atmosphere_extras(day);
}

void daytime_tint_haze(void) {
    const struct SceneDay *day = &gSceneEffects.day;
    if (day->active) {
        for (s32 i = 0; i < 3; i++) {
            gSceneEffects.haze_color[i] = mixed(gSceneEffects.haze_color[i], day->haze[i], day->own_haze);
        }
    }
}
