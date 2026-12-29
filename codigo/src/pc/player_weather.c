#include <math.h>
#include <stdbool.h>
#include <string.h>

#include "sm64.h"
#include "audio/external.h"
#include "engine/math_util.h"
#include "engine/surface_collision.h"
#include "game/area.h"
#include "game/game_init.h"
#include "game/level_update.h"
#include "game/mario.h"
#include "game/object_list_processor.h"
#include "controls.h"
#include "graphics_options.h"
#include "ground.h"
#include "leaves.h"
#include "particles.h"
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

// Idle cleaning animations: shaking off water or snow, and brushing off mud with both hands
enum CleanKind { CLEAN_NONE, CLEAN_WATER, CLEAN_SNOW, CLEAN_MUD };
#define PLAYER_JOINTS 21
#define JOINT_TORSO 3
#define JOINT_HEAD 4
#define JOINT_L_ARM 6
#define JOINT_L_FOREARM 7
#define JOINT_R_ARM 10
#define JOINT_R_FOREARM 11

static enum CleanKind sCleanKind;
static int sCleanFrame, sCleanDuration;
static int sIdleFrames, sCleanCooldown;
static s16 sJointOffset[2][PLAYER_JOINTS][3]; // [0] = previous update, [1] = current update
static s16 sPrevHealth;
static u32 sPrevAction;
static bool sPrevInWater;
static int sBreathTimer, sDripTimer;

static float approach(float x, float target, float step) {
    return x < target ? fminf(x + step, target) : fmaxf(x - step, target);
}

static float smoothstep01(float t) {
    t = t <= 0.0f ? 0.0f : t >= 1.0f ? 1.0f : t;
    return t * t * (3.0f - 2.0f * t);
}

static s16 to_angle(float value) {
    return (s16) lroundf(value);
}

static void add_joint(int joint, float x, float y, float z) {
    sJointOffset[1][joint][0] += to_angle(x);
    sJointOffset[1][joint][1] += to_angle(y);
    sJointOffset[1][joint][2] += to_angle(z);
}

static void reset_clean(void) {
    sCleanKind = CLEAN_NONE;
    sCleanFrame = 0;
    sCleanDuration = 0;
    sIdleFrames = 0;
    memset(sJointOffset, 0, sizeof(sJointOffset));
}

static bool can_clean_now(struct MarioState *m) {
    if (m->action != ACT_IDLE || m->heldObj != NULL || m->floor == NULL || m->health < 0x100
        || m->waterLevel - m->pos[1] >= 10.0f || m->quicksandDepth > 0.0f
        || gCurrDemoInput != NULL || gCurrCreditsEntry != NULL || gTimeStopState != 0) {
        return false;
    }
    return m->floor->normal.y >= 0.7f && m->floor->type != SURFACE_BURNING && m->floor->type != SURFACE_DEATH_PLANE
           && !SURFACE_IS_QUICKSAND(m->floor->type) && m->floor->type != SURFACE_INSTANT_MOVING_QUICKSAND;
}

static void spawn_clean_burst(struct MarioState *m, s32 kind, float forward, float side, float height, float strength) {
    float fx = sins(m->faceAngle[1]), fz = coss(m->faceAngle[1]);
    float rx = -fz, rz = fx;
    particles_burst(kind, m->pos[0] + fx * forward + rx * side, m->pos[1] + height, m->pos[2] + fz * forward + rz * side, strength);
}

static void update_clean(struct MarioState *m, const struct WeatherHere *here) {
    memcpy(sJointOffset[0], sJointOffset[1], sizeof(sJointOffset[0]));
    memset(sJointOffset[1], 0, sizeof(sJointOffset[1]));

    if (sCleanCooldown > 0) {
        sCleanCooldown--;
    }

    if (!can_clean_now(m)) {
        // Cancel immediately on any player movement or action; fade joints smoothly to zero
        sCleanKind = CLEAN_NONE;
        sCleanFrame = 0;
        sCleanDuration = 0;
        sIdleFrames = 0;
        return;
    }

    float water_under = puddles_water_under(m);
    float mud_under = puddles_mud_under(m);
    bool dry_from_water = here->rain < 0.05f && water_under < 0.35f;
    bool off_mud = mud_under < 0.25f;

    if (sCleanKind == CLEAN_NONE) {
        sIdleFrames++;
        if (sCleanCooldown > 0 || sIdleFrames < 10) {
            return;
        }
        if (dry_from_water && (sWet[1] > 0.35f || sWet[0] > 0.45f)) {
            sCleanKind = CLEAN_WATER;
            sCleanDuration = 34;
        } else if ((here->snow < 0.10f && sSnow > 0.20f) || (sIdleFrames >= 24 && sSnow > 0.35f)) {
            sCleanKind = CLEAN_SNOW;
            sCleanDuration = 36;
        } else if (off_mud && (sMud[0] > 0.30f || sMud[1] > 0.25f)) {
            sCleanKind = CLEAN_MUD;
            sCleanDuration = 48;
        } else {
            return;
        }
        sCleanFrame = 0;
    }

    int f = sCleanFrame++;
    float t = (float) f / (float) sCleanDuration;
    if (f >= sCleanDuration) {
        enum CleanKind finished = sCleanKind;
        sCleanKind = CLEAN_NONE;
        sCleanFrame = 0;
        sCleanDuration = 0;
        sIdleFrames = 0;
        // Longer cooldown when snowing so he does not repeat continuously in a snowstorm
        sCleanCooldown = finished == CLEAN_SNOW && here->snow >= 0.10f ? 360 : 35;
        return;
    }

    float env = smoothstep01(t / 0.16f) * smoothstep01((1.0f - t) / 0.20f);

    if (sCleanKind == CLEAN_WATER || sCleanKind == CLEAN_SNOW) {
        bool snow = sCleanKind == CLEAN_SNOW;
        float cycles = snow ? 4.5f : 5.5f;
        float phase = t * cycles * 6.2831853f;
        float s = sinf(phase), s_head = sinf(phase - 0.55f), s_arm = sinf(phase + 0.7f);

        // Brisk full-body shake: torso twists around spine, head whips with slight lag, arms shake outward
        add_joint(JOINT_TORSO, env * (snow ? 6200.0f : 7000.0f) * s, env * 2200.0f * s, env * 2000.0f);
        add_joint(JOINT_HEAD, env * (snow ? 8200.0f : 9200.0f) * s_head, env * 2600.0f * s_head, env * 1200.0f);
        add_joint(JOINT_L_ARM, env * (2400.0f * s_arm), env * (-3000.0f + 2200.0f * s_arm), env * (-4200.0f + 1600.0f * s));
        add_joint(JOINT_L_FOREARM, 0.0f, 0.0f, env * (-3200.0f + 1800.0f * s_arm));
        add_joint(JOINT_R_ARM, env * (2400.0f * s_arm), env * (3000.0f + 2200.0f * s_arm), env * (-4200.0f - 1600.0f * s));
        add_joint(JOINT_R_FOREARM, 0.0f, 0.0f, env * (-3200.0f - 1800.0f * s_arm));

        // Whip the cap side to side in sync with the head shake
        float rx = -coss(m->faceAngle[1]), rz = sins(m->faceAngle[1]);
        sSwaySpeed[0] += rx * env * s_head * 6.5f;
        sSwaySpeed[2] += rz * env * s_head * 6.5f;

        if (m->marioBodyState != NULL) {
            m->marioBodyState->handState = MARIO_HAND_OPEN;
            if (env > 0.45f) {
                m->marioBodyState->eyeState = snow ? MARIO_EYES_HALF_CLOSED : MARIO_EYES_CLOSED;
            }
        }

        // Remove water or snow from his body during the shake
        if (snow) {
            sSnow = approach(sSnow, 0.0f, 0.040f);
        } else {
            sWet[0] = approach(sWet[0], 0.0f, 0.045f);
            sWet[1] = approach(sWet[1], 0.0f, 0.045f);
        }

        // Spray droplets or snow puffs off his body and play subtle shake sounds
        if (f >= 4 && f <= sCleanDuration - 6 && (f % 3 == 0)) {
            float side = ((f / 3) & 1) ? 26.0f : -26.0f;
            float height = snow ? (85.0f + ((f * 17) % 45)) : (65.0f + ((f * 19) % 50));
            spawn_clean_burst(m, snow ? BURST_SNOW : BURST_WATER, 8.0f, side, height, snow ? 0.65f : 0.55f);
        }
        if (f == 6 || f == 16 || f == 24) {
            play_sound(snow ? SOUND_ACTION_PAT_BACK : SOUND_ACTION_SWIM, m->marioObj->header.gfx.cameraToObject);
            controls_rumble(0.10f, 0.25f, 65);
        }
    } else if (sCleanKind == CLEAN_MUD) {
        // Two-phase brushing motion:
        // Phase 1 (t < 0.48): both hands sweep down across chest and overalls
        // Phase 2 (t >= 0.48): leans further forward and sweeps down both thighs/legs
        float phase_blend = smoothstep01((t - 0.42f) / 0.14f);
        float chest_w = env * (1.0f - phase_blend);
        float leg_w = env * phase_blend;

        // Brisk alternating brushing strokes (4 strokes total: 2 on chest, 2 on legs)
        float stroke = t * 4.0f * 6.2831853f;
        float sl = sinf(stroke);
        float sr = sinf(stroke + 1.1f); // Slight alternation between left and right hand
        float twist = 0.5f * (sl - sr);

        // Torso leans forward slightly for chest, further forward for legs; head looks down
        add_joint(JOINT_TORSO, env * 1400.0f * twist, 0.0f, chest_w * 2600.0f + leg_w * 5400.0f);
        add_joint(JOINT_HEAD, env * -1200.0f * twist, 0.0f, chest_w * 3600.0f + leg_w * 4800.0f);

        // Chest brushing pose: arms inward across chest, sweeping up and down
        add_joint(JOINT_L_ARM, chest_w * (9800.0f + 1600.0f * sl), chest_w * (7200.0f - 1400.0f * sl), chest_w * (-10500.0f + 4200.0f * sl));
        add_joint(JOINT_L_FOREARM, 0.0f, 0.0f, chest_w * (-2600.0f + 3600.0f * sl));
        add_joint(JOINT_R_ARM, chest_w * (-9800.0f - 1600.0f * sr), chest_w * (-7200.0f + 1400.0f * sr), chest_w * (-10500.0f + 4200.0f * sr));
        add_joint(JOINT_R_FOREARM, 0.0f, 0.0f, chest_w * (-2600.0f + 3600.0f * sr));

        // Leg brushing pose: arms lower down in front of thighs, sweeping downward along legs
        add_joint(JOINT_L_ARM, leg_w * (5600.0f + 1200.0f * sl), leg_w * (6200.0f - 1200.0f * sl), leg_w * (-4600.0f + 3400.0f * sl));
        add_joint(JOINT_L_FOREARM, 0.0f, 0.0f, leg_w * (3200.0f + 4000.0f * sl));
        add_joint(JOINT_R_ARM, leg_w * (-5600.0f - 1200.0f * sr), leg_w * (-6200.0f + 1200.0f * sr), leg_w * (-4600.0f + 3400.0f * sr));
        add_joint(JOINT_R_FOREARM, 0.0f, 0.0f, leg_w * (3200.0f + 4000.0f * sr));

        if (m->marioBodyState != NULL) {
            m->marioBodyState->handState = MARIO_HAND_OPEN;
        }

        // Clear upper body mud during chest strokes, and leg mud during leg strokes
        if (t < 0.50f) {
            sMud[1] = approach(sMud[1], 0.0f, 0.055f);
            sMud[0] = approach(sMud[0], 0.0f, 0.010f);
        } else {
            sMud[1] = approach(sMud[1], 0.0f, 0.040f);
            sMud[0] = approach(sMud[0], 0.0f, 0.055f);
        }

        // Spawn mud clumps and play cloth-patting sound at each brushing stroke
        if (f == 8 || f == 19) {
            spawn_clean_burst(m, BURST_MUD, 24.0f, f == 8 ? 14.0f : -14.0f, 82.0f, 0.45f);
            play_sound(SOUND_ACTION_PAT_BACK, m->marioObj->header.gfx.cameraToObject);
        } else if (f == 29 || f == 39) {
            spawn_clean_burst(m, BURST_MUD, 26.0f, f == 29 ? 14.0f : -14.0f, 40.0f, 0.50f);
            play_sound(SOUND_ACTION_PAT_BACK, m->marioObj->header.gfx.cameraToObject);
        }
    }
}

void player_weather_joint_offset(int joint, s16 prev[3], s16 curr[3]) {
    if (joint > 0 && joint < PLAYER_JOINTS) {
        memcpy(prev, sJointOffset[0][joint], 3 * sizeof(s16));
        memcpy(curr, sJointOffset[1][joint], 3 * sizeof(s16));
    } else {
        prev[0] = prev[1] = prev[2] = 0;
        curr[0] = curr[1] = curr[2] = 0;
    }
}

static bool slides_on_belly(struct MarioState *m) {
    return m->action == ACT_DIVE_SLIDE || m->action == ACT_STOMACH_SLIDE || m->action == ACT_STOMACH_SLIDE_STOP;
}

static void update_water_and_snow(struct MarioState *m, const struct WeatherHere *here) {
    bool hot = gCurrLevelNum == LEVEL_SSL || gCurrLevelNum == LEVEL_LLL || gCurrLevelNum == LEVEL_BITFS || gCurrLevelNum == LEVEL_BOWSER_2;
    bool burning = m->action == ACT_BURNING_GROUND || m->action == ACT_BURNING_JUMP || m->action == ACT_BURNING_FALL;
    float deep = m->waterLevel - m->pos[1];
    bool swims = (m->action & ACT_GROUP_MASK) == ACT_GROUP_SUBMERGED;

    bool sunny = gSceneEffects.open_sky && gSceneEffects.day.night < 0.35f && gSceneEffects.clouds < 0.40f;
    for (int i = 0; i < 2; i++) {
        float most = fminf(here->rain * 1.5f, 1.0f);
        if (swims || deep > (i == 0 ? 15.0f : 90.0f)) {
            sWet[i] = 1.0f;
        } else if (here->rain > 0.0f && sWet[i] < most) {
            sWet[i] = approach(sWet[i], most, GETS_WET * here->rain);
        } else if (here->rain == 0.0f) {
            float dryRate = burning ? 0.05f : hot ? DRIES_IN_HEAT : sunny ? (DRIES * 1.75f) : DRIES;
            sWet[i] = approach(sWet[i], 0.0f, dryRate);
        }
    }

    if (swims || deep > 90.0f || burning) {
        sSnow = 0.0f;
    } else if (slides_on_belly(m) && m->floor != NULL && m->pos[1] < m->floorHeight + 20.0f
               && ground_at(m->pos[0], m->floorHeight, m->pos[2]) == GROUND_SNOW) {
        sSnow = approach(sSnow, MOST_SNOW, 0.03f);
    } else if (here->snow > 0.05f) {
        // Accumulates only during active snowfall; brisk running shakes flakes off naturally
        float speed = fminf(sqrtf(m->vel[0] * m->vel[0] + m->vel[1] * m->vel[1] + m->vel[2] * m->vel[2]) / 32.0f, 1.5f);
        sSnow = fminf(sSnow + GETS_SNOW * here->snow, MOST_SNOW);
        sSnow -= sSnow * 0.0028f * speed;
    } else if (sSnow > 0.0f) {
        float meltRate = hot ? 4.0f * MELTS : sunny ? 1.85f * MELTS : MELTS;
        sSnow = approach(sSnow, 0.0f, meltRate);
        if (!hot && !sunny) {
            for (int i = 0; i < 2; i++) {
                sWet[i] = fminf(sWet[i] + 0.35f * MELTS, 0.65f);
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
    controls_rumble(0.75f, 0.35f, 160);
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

// Mario plunged deep into snow (or sand), wiggles inside the hole, or pops back out!
void player_weather_snow_bury(struct MarioState *m, s32 stage) {
    bool isSnow = (gCurrLevelNum == LEVEL_CCM || gCurrLevelNum == LEVEL_SL
                   || (m->terrainSoundAddend >> 16) == SOUND_TERRAIN_SNOW);
    if (stage == 0) {
        controls_rumble(0.85f, 0.50f, 185);
        if (configPlayerWeather && isSnow) {
            sSnow = MOST_SNOW;
        }
    } else if (stage == 1) {
        controls_rumble(0.14f, 0.24f, 50);
        if (configPlayerWeather && isSnow) {
            sSnow = fmaxf(sSnow, MOST_SNOW * 0.90f);
        }
    } else if (stage == 2) {
        controls_rumble(0.55f, 0.35f, 115);
        if (configPlayerWeather && isSnow) {
            sSnow = MOST_SNOW;
        }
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

static void update_micro_details(struct MarioState *m, const struct WeatherHere *here) {
    bool swims = (m->action & ACT_GROUP_MASK) == ACT_GROUP_SUBMERGED;
    bool in_water = swims || (m->waterLevel - m->pos[1] >= 15.0f);

    // Tactile rumble feedback for damage, water entry, and heavy impacts
    if (sPrevHealth > 0 && m->health < sPrevHealth && (sPrevHealth - m->health) >= 0x80) {
        controls_rumble(0.65f, 0.55f, 180);
    }
    if (!sPrevInWater && in_water && sPrevAction != 0) {
        controls_rumble(0.28f, 0.18f, 120);
    }
    if (m->action != sPrevAction) {
        if (m->action == ACT_GROUND_POUND_LAND || m->action == ACT_HARD_BACKWARD_GROUND_KB || m->action == ACT_HARD_FORWARD_GROUND_KB) {
            controls_rumble(0.55f, 0.25f, 130);
            if (m->action == ACT_GROUND_POUND_LAND) {
                leaves_shake_trees(m->pos[0], m->pos[1], m->pos[2], 320.0f, 16);
                leaves_push(m->pos[0], m->pos[1], m->pos[2], 240.0f, 1.45f);
            }
        } else if (m->action == ACT_AIR_HIT_WALL || m->action == ACT_GROUND_BONK || m->action == ACT_SOFT_BONK
                   || m->action == ACT_BACKWARD_AIR_KB || m->action == ACT_BACKWARD_GROUND_KB) {
            controls_rumble(0.32f, 0.22f, 90);
            leaves_shake_trees(m->pos[0], m->pos[1], m->pos[2], 150.0f, 12);
        } else if (m->action == ACT_GRAB_POLE_SLOW || m->action == ACT_GRAB_POLE_FAST) {
            leaves_shake_trees(m->pos[0], m->pos[1], m->pos[2], 120.0f, 10);
        }
    }
    if (m->action == ACT_CLIMBING_POLE || m->action == ACT_TOP_OF_POLE_TRANSITION
        || (m->action == ACT_HOLDING_POLE && (gGlobalTimer % 28) == 0)) {
        static int sTreeClimbTimer;
        if (++sTreeClimbTimer >= 14) {
            sTreeClimbTimer = 0;
            leaves_shake_trees(m->pos[0], m->pos[1], m->pos[2], 120.0f, 5);
        }
    }
    sPrevHealth = m->health;
    sPrevAction = m->action;
    sPrevInWater = in_water;

    if (!configPlayerWeather || gTimeStopState != 0 || in_water) {
        return;
    }

    // Visible cold breath vapor puffs in snowy places (both idle and lightly jogging)
    bool cold = gCurrLevelNum == LEVEL_CCM || gCurrLevelNum == LEVEL_SL || here->snow > 0.05f
                || (m->floor != NULL && ground_at(m->pos[0], m->floorHeight, m->pos[2]) == GROUND_SNOW);
    if (cold) {
        bool running = m->forwardVel > 10.0f;
        int period = running ? 34 : 74;
        if (++sBreathTimer == period - 4 || (!running && sBreathTimer == period - 1)) {
            spawn_clean_burst(m, BURST_BREATH, 18.0f, 0.0f, 118.0f, running ? 0.36f : 0.45f);
        } else if (sBreathTimer >= period) {
            sBreathTimer = 0;
        }
    } else {
        sBreathTimer = 45;
    }

    // Wing Cap aerodynamic condensation trails off both wingtips during flight (slightly richer in rain)
    bool is_flying = (m->action == ACT_FLYING || m->action == ACT_FLYING_TRIPLE_JUMP);
    if ((m->flags & MARIO_WING_CAP) && is_flying) {
        if ((gGlobalTimer & 1) == 0) {
            float side = ((gGlobalTimer >> 1) & 1) ? 34.0f : -34.0f;
            float spd = fminf(fmaxf(m->forwardVel / 48.0f, 0.35f), 1.0f);
            float rainBoost = here->rain > 0.10f ? (1.0f + 0.30f * here->rain) : 1.0f;
            spawn_clean_burst(m, BURST_BREATH, -20.0f, side, 62.0f, 0.30f * spd * rainBoost);
        }
        if (m->forwardVel > 44.0f && (gGlobalTimer % 10) == 0) {
            controls_rumble(0.06f, 0.14f, 60);
        }
    }

    // Skid dust & volcanic ash clouds when braking, sharp turning, or sliding
    if (m->floor != NULL && m->pos[1] < m->floorHeight + 18.0f && fabsf(m->forwardVel) > 12.0f
        && (m->action == ACT_BRAKING || m->action == ACT_TURNING_AROUND || m->action == ACT_BUTT_SLIDE || m->action == ACT_STOMACH_SLIDE)) {
        static int sSkidTimer;
        if (++sSkidTimer >= 4) {
            sSkidTimer = 0;
            bool lavaLevel = gCurrLevelNum == LEVEL_LLL || gCurrLevelNum == LEVEL_BITFS || gCurrLevelNum == LEVEL_BOWSER_2;
            enum GroundKind g = ground_at(m->pos[0], m->floorHeight, m->pos[2]);
            s32 burstKind = lavaLevel ? BURST_ASH
                            : g == GROUND_SNOW ? BURST_SNOW
                            : g == GROUND_SAND ? BURST_SAND
                            : BURST_EARTH;
            particles_burst(burstKind, m->pos[0], m->floorHeight + 6.0f, m->pos[2], 0.35f + 0.012f * fabsf(m->forwardVel));
        }
    }

    // Subtle occasional raindrop splashes on Mario's cap only when standing/walking upright (never floating above wings in flight or crouches)
    unsigned int actGroup = m->action & ACT_GROUP_MASK;
    bool uprightOnFoot = !is_flying
                         && (actGroup == ACT_GROUP_STATIONARY || actGroup == ACT_GROUP_MOVING)
                         && !(m->action & ACT_FLAG_SHORT_HITBOX)
                         && m->action != ACT_STOMACH_SLIDE && m->action != ACT_DIVE_SLIDE
                         && m->action != ACT_BUTT_SLIDE && m->action != ACT_CROUCH_SLIDE;
    if (here->rain > 0.20f && uprightOnFoot && sCleanKind != CLEAN_WATER) {
        static int sRainHitTimer;
        int hitPeriod = here->rain > 0.70f ? 14 : 22;
        if (++sRainHitTimer >= hitPeriod) {
            sRainHitTimer = 0;
            u32 h = gGlobalTimer * 2654435761u;
            bool onHat = ((h >> 24) & 3u) != 0u;
            float fwd = onHat ? ((float) ((h >> 16) % 14) - 7.0f) : ((float) ((h >> 16) % 10) - 5.0f);
            float side = onHat ? ((float) ((h >> 8) % 16) - 8.0f) : (((h >> 20) & 1u) ? 18.0f : -18.0f);
            float height = onHat ? 136.0f : 104.0f;
            spawn_clean_burst(m, BURST_WATER, fwd, side, height, 0.032f + 0.022f * here->rain);
        }
    }

    // Water droplets dripping off his clothes while soaked
    if (sWet[1] > 0.45f && sCleanKind != CLEAN_WATER && here->rain < 0.15f) {
        if (++sDripTimer >= 11) {
            sDripTimer = 0;
            float fwd = (float) ((gGlobalTimer * 7) % 18) - 9.0f;
            float side = (float) ((gGlobalTimer * 13) % 28) - 14.0f;
            float height = 45.0f + (float) ((gGlobalTimer * 11) % 55);
            spawn_clean_burst(m, BURST_WATER, fwd, side, height, 0.14f);
        }
    } else {
        sDripTimer = 0;
    }

    // Water runoff droplets dripping off tilted wet bridges and seesaw platforms
    if (configPuddles && (gSceneEffects.wetness > 0.18f || gSceneEffects.puddles > 0.35f)
        && m->floor != NULL && m->floor->object != NULL
        && m->pos[1] < m->floorHeight + 25.0f && m->floor->normal.y < 0.990f && m->floor->normal.y > 0.70f) {
        static int sRunoffTimer;
        float tilt = fminf(1.0f, (0.990f - m->floor->normal.y) / 0.055f);
        int period = tilt > 0.6f ? 8 : 13;
        if (++sRunoffTimer >= period) {
            sRunoffTimer = 0;
            float nx = m->floor->normal.x, nz = m->floor->normal.z;
            float nlen = sqrtf(nx * nx + nz * nz);
            if (nlen > 0.001f) {
                float dx_dir = nx / nlen, dz_dir = nz / nlen;
                float along = 45.0f + (float) ((gGlobalTimer * 29) % 100);
                float across = (float) ((gGlobalTimer * 37) % 80) - 40.0f;
                float ox = dx_dir * along - dz_dir * across;
                float oz = dz_dir * along + dx_dir * across;
                float bx = m->pos[0] + ox;
                float bz = m->pos[2] + oz;
                float by = m->floorHeight - (nx * ox + nz * oz) / m->floor->normal.y + 2.0f;
                particles_burst(BURST_WATER, bx, by, bz, 0.10f + 0.10f * tilt);
            }
        }
    }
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
        reset_clean();
    } else {
        update_water_and_snow(m, &here);
        update_mud(m, &here);
        update_clean(m, &here);
        update_cap(m, &here);
    }
    update_micro_details(m, &here);
    memcpy(gSceneEffects.player_wet, sWet, sizeof(sWet));
    memcpy(gSceneEffects.player_mud, sMud, sizeof(sMud));
    gSceneEffects.player_snow = sSnow;
    gSceneEffects.player_water = m->waterLevel;
    memcpy(gSceneEffects.player_sway[0], gSceneEffects.player_sway[1], sizeof(sSway));
    memcpy(gSceneEffects.player_sway[1], sSway, sizeof(sSway));
}
