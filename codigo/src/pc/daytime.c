// Day, sunset and night, in the castle grounds and some levels in the open. Everywhere else it is always the original day.

#include <math.h>
#include <string.h>

#include "sm64.h"
#include "behavior_data.h"
#include "game/area.h"
#include "game/ingame_menu.h"
#include "game/level_update.h"
#include "game/object_list_processor.h"

#include "daytime.h"
#include "graphics_options.h"

extern s16 gMenuMode;

// A whole day, in updates of the game: 20 minutes
#define DAY_LENGTH (30.0f * 60.0f * 20.0f)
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
    { { -3491, 1470, -5556 }, { -1, 0, 0 }, 160, 160 }, { { -3491, 1467, -4842 }, { -1, 0, 0 }, 160, 160 },
    { { -3491, 1470, -4122 }, { -1, 0, 0 }, 160, 160 }, { { 3493, 1469, -4841 }, { 1, 0, 0 }, 160, 160 },
    { { 3492, 1470, -4125 }, { 1, 0, 0 }, 160, 160 },   { { 3493, 1469, -5557 }, { 1, 0, 0 }, 160, 160 },
    { { -3697, 1842, -2845 }, { -0.894f, 0, 0.447f }, 154, 154 }, { { -3388, 1842, -2530 }, { -0.446f, 0, 0.895f }, 154, 154 },
    { { 3388, 1842, -2530 }, { 0.446f, 0, 0.895f }, 154, 154 },   { { 3698, 1842, -2845 }, { 0.894f, 0, 0.447f }, 154, 154 },
    { { -1788, 1897, -2576 }, { -0.197f, 0, 0.980f }, 160, 160 }, { { -1788, 1180, -2576 }, { -0.197f, 0, 0.980f }, 160, 160 },
    { { -2290, 1180, -2676 }, { -0.197f, 0, 0.980f }, 160, 160 }, { { -2290, 1897, -2676 }, { -0.197f, 0, 0.980f }, 160, 160 },
    { { 2291, 1180, -2676 }, { 0.197f, 0, 0.980f }, 160, 160 },   { { 1789, 1897, -2576 }, { 0.197f, 0, 0.980f }, 160, 160 },
    { { 2291, 1897, -2676 }, { 0.197f, 0, 0.980f }, 160, 160 },   { { 1789, 1180, -2576 }, { 0.197f, 0, 0.980f }, 160, 160 },
    { { 5, 5940, -3397 }, { 0, 0, 1 }, 153, 154 },      { { -5, 4307, -2988 }, { 0, 0, 1 }, 160, 160 },
    // The princess
    { { 0, 2604, -2037 }, { 0, 0, 1 }, 402, 402 },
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
            return true;
        case LEVEL_BOB:
        case LEVEL_WF:
        case LEVEL_TTM: // The others are the slide
            return gCurrAreaIndex == 1;
        case LEVEL_THI: // Huge and tiny. The third one is the cave.
            return gCurrAreaIndex == 1 || gCurrAreaIndex == 2;
    }
    return false;
}

static void collect_local_lamps(struct SceneDay *day) {
    day->num_lamps = 0;
    if (!gCanDrawClouds || !configBloom || gCurrentArea == NULL || gMarioState == NULL) {
        return;
    }

    // Collect live flame/torch objects in the current level (BBH, HMC, SSL, LLL, BITFS, etc.)
    const BehaviorScript *flame1 = segmented_to_virtual(bhvFlame);
    const BehaviorScript *flame2 = segmented_to_virtual(bhvFlameLargeBurningOut);
    const f32 px = gMarioState->pos[0], py = gMarioState->pos[1], pz = gMarioState->pos[2];
    f32 bestDist[MAX_SCENE_LAMPS];
    const s32 lists[2] = { OBJ_LIST_LEVEL, OBJ_LIST_DEFAULT };

    for (s32 l = 0; l < 2; l++) {
        struct ObjectNode *head = &gObjectLists[lists[l]];
        for (struct Object *obj = (struct Object *) head->next; (struct ObjectNode *) obj != head; obj = (struct Object *) obj->header.next) {
            if (!(obj->activeFlags & ACTIVE_FLAG_ACTIVE)) {
                continue;
            }
            if (obj->behavior != flame1 && obj->behavior != flame2) {
                continue;
            }
            f32 dx = obj->oPosX - px, dy = obj->oPosY - py, dz = obj->oPosZ - pz;
            f32 dist2 = dx * dx + dy * dy + dz * dz;
            if (dist2 > 4500.0f * 4500.0f) {
                continue;
            }
            s32 slot = day->num_lamps;
            if (slot == MAX_SCENE_LAMPS) {
                slot = 0;
                for (s32 k = 1; k < MAX_SCENE_LAMPS; k++) {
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
            // Zero facing signals an omnidirectional flickering firelight in draw_lamps()
            day->lamps[slot] = (struct SceneLamp) {
                .position = { obj->oPosX, obj->oPosY + 35.0f, obj->oPosZ },
                .facing = { 0.0f, 0.0f, 0.0f },
                .half_width = 16.0f,
                .half_height = 20.0f,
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
            };
        }
    }
}

void daytime_update(void) {
    struct SceneDay *day = &gSceneEffects.day;
    // The story begins and ends by day
    bool story = gCurrCreditsEntry != NULL || (gMarioState != NULL && gMarioState->action == ACT_INTRO_CUTSCENE);

    if (gMenuMode == MENU_MODE_NONE && !story && gCurrentArea != NULL) {
        sTime += 1.0f / DAY_LENGTH;
        if (sTime >= 1.0f) {
            sTime -= 1.0f;
        }
    }
    day->active = has_day_and_night() && !story;
    if (!day->active) {
        static const f32 usual[3] = { 0.4823f, 0.7436f, 0.4723f };
        memcpy(day->light_from, usual, sizeof(usual));
        day->lean[0] = 0.42f, day->lean[1] = 0.40f;
        day->shadow = 1.0f;
        day->night = 0.0f;
        day->light[0] = day->light[1] = day->light[2] = 1.0f;
        collect_local_lamps(day);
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
    sun_at(t > 0.95f ? t - 1.0f : t, day->sun);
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
}

void daytime_tint_haze(void) {
    const struct SceneDay *day = &gSceneEffects.day;
    if (day->active) {
        for (s32 i = 0; i < 3; i++) {
            gSceneEffects.haze_color[i] = mixed(gSceneEffects.haze_color[i], day->haze[i], day->own_haze);
        }
    }
}
