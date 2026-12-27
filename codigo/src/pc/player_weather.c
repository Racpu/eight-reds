#include <math.h>
#include <stdbool.h>
#include <string.h>

#include "sm64.h"
#include "engine/math_util.h"
#include "engine/surface_collision.h"
#include "game/area.h"
#include "game/game_init.h"
#include "game/level_update.h"
#include "game/mario.h"
#include "game/object_list_processor.h"
#include "graphics_options.h"
#include "ground.h"
#include "player_weather.h"
#include "puddles.h"
#include "weather.h"

// Per update of the game, of which there are 30 in a second
#define GETS_WET 0.0050f      // In heavy rain
#define DRIES 0.0011f
#define DRIES_IN_HEAT 0.0045f
#define GETS_SNOW 0.0022f
#define MOST_SNOW 0.8f
#define MELTS 0.0030f

#define RAIN_CLEANS 0.0007f   // Heavy rain
#define MUD_FALLS_OFF 0.0004f

#define MOST_SWAY 22.0f       // Of the top of the cap, in world units
#define STIFFNESS 0.16f       // Of the cap
#define DAMPING 0.30f

// Wind below the first one doesn't push him, and from the second one on it doesn't get stronger
#define WEAKEST_PUSH 11.0f
#define STRONGEST_PUSH 36.0f
#define PUSH_IN_AIR 2.0f      // Units per update, of the strongest. He runs at 32.
#define PUSH_ON_GROUND 1.4f

static float sWet[2]; // Legs, and the rest
static float sSnow;
static float sMud[2]; // Feet and legs, and the rest
static float sSway[3], sSwaySpeed[3];
static float sLast[3];
static bool sKnowsLast;

static float approach(float x, float target, float step) {
    return x < target ? fminf(x + step, target) : fmaxf(x - step, target);
}

static bool slides_on_belly(struct MarioState *m) {
    return m->action == ACT_DIVE_SLIDE || m->action == ACT_STOMACH_SLIDE || m->action == ACT_STOMACH_SLIDE_STOP;
}

static void update_water_and_snow(struct MarioState *m, const struct WeatherHere *here) {
    bool hot = gCurrLevelNum == LEVEL_SSL || gCurrLevelNum == LEVEL_LLL || gCurrLevelNum == LEVEL_BITFS || gCurrLevelNum == LEVEL_BOWSER_2;
    bool burning = m->action == ACT_BURNING_GROUND || m->action == ACT_BURNING_JUMP || m->action == ACT_BURNING_FALL;
    float deep = m->waterLevel - m->pos[1];
    bool swims = (m->action & ACT_GROUP_MASK) == ACT_GROUP_SUBMERGED;

    for (int i = 0; i < 2; i++) {
        float most = fminf(here->rain * 1.5f, 1.0f);
        if (swims || deep > (i == 0 ? 15.0f : 90.0f)) {
            sWet[i] = 1.0f;
        } else if (here->rain > 0.0f && sWet[i] < most) {
            sWet[i] = approach(sWet[i], most, GETS_WET * here->rain);
        } else if (here->rain == 0.0f) {
            sWet[i] = approach(sWet[i], 0.0f, burning ? 0.05f : hot ? DRIES_IN_HEAT : DRIES);
        }
    }

    if (swims || deep > 90.0f || burning) {
        sSnow = 0.0f;
    } else if (slides_on_belly(m) && m->floor != NULL && m->pos[1] < m->floorHeight + 20.0f
               && ground_at(m->pos[0], m->floorHeight, m->pos[2]) == GROUND_SNOW) {
        sSnow = approach(sSnow, MOST_SNOW, 0.03f);
    } else if (here->snow > 0.0f) {
        // Some of it falls off when he moves
        float speed = fminf(sqrtf(m->vel[0] * m->vel[0] + m->vel[1] * m->vel[1] + m->vel[2] * m->vel[2]) / 32.0f, 1.5f);
        sSnow = fminf(sSnow + GETS_SNOW * here->snow, MOST_SNOW);
        sSnow -= sSnow * 0.0028f * speed;
    } else if (sSnow > 0.0f) {
        sSnow = approach(sSnow, 0.0f, hot ? 4.0f * MELTS : MELTS);
        if (!hot) {
            for (int i = 0; i < 2; i++) {
                sWet[i] = fminf(sWet[i] + 0.6f * MELTS, 1.0f);
            }
        }
    }
}

void player_weather_step(struct MarioState *m, float strength) {
    if (!configPlayerWeather) {
        return;
    }
    float mud = puddles_mud_under(m), water = puddles_water_under(m);
    if (mud > 0.3f) {
        // The faster he goes, the higher it flies
        sMud[0] = fminf(sMud[0] + (0.05f + 0.07f * strength) * mud, 1.0f);
        sMud[1] = fmaxf(sMud[1], fminf(sMud[1] + 0.012f * strength * mud, 0.35f));
    } else if (water > 0.5f) {
        sMud[0] = approach(sMud[0], 0.0f, 0.05f); // Clean water on stone
    }
    if (water > 0.5f) {
        sWet[0] = fminf(sWet[0] + 0.10f + 0.10f * strength, 1.0f);
    }
}

// He falls on his behind in it
void player_weather_pound(struct MarioState *m) {
    float mud = puddles_mud_under(m), water = puddles_water_under(m);
    if (!configPlayerWeather) {
        return;
    }
    if (mud > 0.3f) {
        sMud[0] = fmaxf(sMud[0], 0.85f * mud);
        sMud[1] = fmaxf(sMud[1], 0.62f * mud);
    }
    if (water > 0.5f) {
        sWet[0] = 1.0f;
        sWet[1] = fmaxf(sWet[1], 0.7f);
    }
}

static void update_mud(struct MarioState *m, const struct WeatherHere *here) {
    float deep = m->waterLevel - m->pos[1];
    bool swims = (m->action & ACT_GROUP_MASK) == ACT_GROUP_SUBMERGED;
    bool lies = slides_on_belly(m) || (m->action & ACT_FLAG_BUTT_OR_STOMACH_SLIDE) || m->action == ACT_FORWARD_GROUND_KB || m->action == ACT_BACKWARD_GROUND_KB
                || m->action == ACT_HARD_FORWARD_GROUND_KB || m->action == ACT_HARD_BACKWARD_GROUND_KB;

    if (lies && puddles_mud_under(m) > 0.4f) {
        sMud[0] = approach(sMud[0], 1.0f, 0.035f);
        sMud[1] = approach(sMud[1], 1.0f, 0.035f);
    }
    for (int i = 0; i < 2; i++) {
        bool washed = swims || deep > (i == 0 ? 15.0f : 90.0f);
        sMud[i] = approach(sMud[i], 0.0f, washed ? 0.03f : here->rain > 0.0f ? RAIN_CLEANS * here->rain : MUD_FALLS_OFF);
    }
}

// The cap hangs on a spring and is pushed by the air that moves past him
static void update_cap(struct MarioState *m, const struct WeatherHere *here) {
    float moved[3], air[3], length = 0.0f;
    float turbulence = 1.0f + 0.30f * sins(gGlobalTimer * 0x0A3D) * sins(gGlobalTimer * 0x02F7) + 0.16f * sins(gGlobalTimer * 0x1911);
    bool swims = (m->action & ACT_GROUP_MASK) == ACT_GROUP_SUBMERGED;

    for (int i = 0; i < 3; i++) {
        moved[i] = sKnowsLast ? m->pos[i] - sLast[i] : 0.0f;
        sLast[i] = m->pos[i];
        length += moved[i] * moved[i];
    }
    sKnowsLast = true;
    if (length > 150.0f * 150.0f) {
        memset(moved, 0, sizeof(moved)); // Put somewhere else, like by a door
    }
    length = 0.0f;
    for (int i = 0; i < 3; i++) {
        air[i] = here->wind[i] * turbulence - moved[i] * (i == 1 ? 0.5f : 0.75f);
        if (swims) {
            air[i] = -moved[i] * 1.5f;
        }
        length += air[i] * air[i];
    }
    length = sqrtf(length);
    // More of it bends the cap less and less
    float strength = MOST_SWAY / (length + 10.0f) * (1.0f - 0.25f * sWet[1]);
    for (int i = 0; i < 3; i++) {
        sSwaySpeed[i] += (air[i] * strength - sSway[i]) * STIFFNESS - sSwaySpeed[i] * DAMPING;
        sSway[i] += sSwaySpeed[i];
    }
    gSceneEffects.player_flutter = fminf(length / 45.0f, 1.0f) * (swims ? 0.0f : 1.0f);
}

// Whether he can be pushed there while he walks: not over an edge, nor on ground that hurts him
static bool is_safe_ground(struct MarioState *m, float x, float z) {
    struct Surface *floor;
    float height = find_floor(x, m->pos[1] + 80.0f, z, &floor);

    return floor != NULL && fabsf(height - m->floorHeight) < 60.0f && floor->type != SURFACE_BURNING && floor->type != SURFACE_DEATH_PLANE
           && !SURFACE_IS_QUICKSAND(floor->type) && floor->type != SURFACE_INSTANT_MOVING_QUICKSAND;
}

static void push(struct MarioState *m, const float wind[3]) {
    float speed = sqrtf(wind[0] * wind[0] + wind[2] * wind[2]);
    unsigned int group = m->action & ACT_GROUP_MASK;
    bool in_air = group == ACT_GROUP_AIRBORNE;
    struct Surface *floor, *ceil;
    Vec3f to;

    // Standing still he holds against it. Not in the desert, where the wind is light. Recorded demos must end like they did.
    if (!configWindPush || speed <= WEAKEST_PUSH || gCurrLevelNum == LEVEL_SSL || (!in_air && group != ACT_GROUP_MOVING)
        || (m->action & ACT_FLAG_INTANGIBLE) || gCurrDemoInput != NULL || gCurrCreditsEntry != NULL || gTimeStopState != 0
        || m->floor == NULL || m->health < 0x100) {
        return;
    }
    float strength = sqrtf(fminf((speed - WEAKEST_PUSH) / (STRONGEST_PUSH - WEAKEST_PUSH), 1.0f)) * (in_air ? PUSH_IN_AIR : PUSH_ON_GROUND);
    float x = wind[0] / speed, z = wind[2] / speed;

    vec3f_set(to, m->pos[0] + x * strength, m->pos[1], m->pos[2] + z * strength);
    if (!in_air && (!is_safe_ground(m, to[0], to[2]) || !is_safe_ground(m, to[0] + x * 50.0f, to[2] + z * 50.0f))) {
        return;
    }
    // The same distances to walls as in mario_step.c
    resolve_and_return_wall_collisions(to, in_air ? 150.0f : 60.0f, 50.0f);
    resolve_and_return_wall_collisions(to, 30.0f, in_air ? 50.0f : 24.0f);
    float height = find_floor(to[0], to[1] + (in_air ? 0.0f : 80.0f), to[2], &floor);
    if (floor == NULL || (in_air && to[1] < height) || (!in_air && fabsf(height - m->floorHeight) >= 60.0f)) {
        return;
    }
    if (!in_air) {
        to[1] = height;
    }
    if (to[1] + 160.0f >= vec3f_find_ceil(to, height, &ceil)) {
        return;
    }
    for (int i = 0; i < 3; i++) {
        m->marioObj->header.gfx.pos[i] += to[i] - m->pos[i];
    }
    vec3f_copy(m->pos, to);
    m->floor = floor;
    m->floorHeight = height;
}

void player_weather_update(struct MarioState *m) {
    struct WeatherHere here;

    weather_at(m->pos, &here);
    push(m, here.wind);
    if (!configPlayerWeather) {
        sWet[0] = sWet[1] = sSnow = sMud[0] = sMud[1] = 0.0f;
        memset(sSway, 0, sizeof(sSway));
        memset(sSwaySpeed, 0, sizeof(sSwaySpeed));
        gSceneEffects.player_flutter = 0.0f;
    } else {
        update_water_and_snow(m, &here);
        update_mud(m, &here);
        update_cap(m, &here);
    }
    memcpy(gSceneEffects.player_wet, sWet, sizeof(sWet));
    memcpy(gSceneEffects.player_mud, sMud, sizeof(sMud));
    gSceneEffects.player_snow = sSnow;
    gSceneEffects.player_water = m->waterLevel;
    memcpy(gSceneEffects.player_sway[0], gSceneEffects.player_sway[1], sizeof(sSway));
    memcpy(gSceneEffects.player_sway[1], sSway, sizeof(sSway));
}
