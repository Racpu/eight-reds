#include <math.h>
#include <stdbool.h>
#include <string.h>

#include "sm64.h"
#include "engine/math_util.h"
#include "game/area.h"
#include "game/game_init.h"
#include "game/level_update.h"
#include "footprints.h"
#include "ground.h"
#include "leaves.h"
#include "graphics_options.h"
#include "player_weather.h"
#include "particles.h"
#include "puddles.h"
#include "weather.h"

#define UPDATES_PER_SECOND 30

// How long they last, in seconds
static const float sLifetimes[] = {
    [PRINT_SAND] = 55, [PRINT_SNOW] = 60, [PRINT_GRASS] = 20, [PRINT_EARTH] = 28, [PRINT_MUD] = 45,
};

#define MAX_SLIDES 256
#define MAX_PRINTS (MAX_SCENE_PRINTS - MAX_SLIDES)

static struct {
    struct ScenePrint print;
    int age;
    bool used;
} sPrints[MAX_PRINTS];
static int sNext;

// Pieces of the tracks he slides
static struct {
    struct ScenePrint print;
    int age;
    bool used;
} sSlides[MAX_SLIDES];
static int sNextSlide, sSlide = -1; // The one that still grows, or -1
static float sSlideFrom[3];
static int sSlideTime;
static s16 sLevel = -1, sArea = -1;

static bool in_water(struct MarioState *m) {
    return (m->action & ACT_GROUP_MASK) == ACT_GROUP_SUBMERGED || m->pos[1] < m->waterLevel - 10;
}

// Only soft ground takes them: grass, earth, sand and snow. Returns -1 elsewhere.
static int print_kind(struct MarioState *m, float x, float z) {
    struct Surface *floor = m->floor;
    if (floor->object != NULL || floor->type == SURFACE_BURNING || floor->type == SURFACE_ICE) {
        return -1;
    }
    enum GroundKind ground = ground_at(x, m->floorHeight, z);
    if (ground == GROUND_UNKNOWN) {
        // Moving sand, and parts of the level that are objects
        switch (m->terrainSoundAddend >> 16) {
            case SOUND_TERRAIN_SAND:
                ground = GROUND_SAND;
                break;
            case SOUND_TERRAIN_SNOW:
                ground = GROUND_SNOW;
                break;
            case SOUND_TERRAIN_GRASS:
                ground = GROUND_GRASS;
                break;
        }
    }
    if (puddles_water_under(m) > 0.5f) {
        return -1; // Nothing stays in water
    }
    bool rain = (gSceneEffects.open_sky && gSceneEffects.wetness > 0.15f) || puddles_mud_under(m) > 0.4f;
    switch (ground) {
        case GROUND_SAND:
            return PRINT_SAND;
        case GROUND_SNOW:
            return PRINT_SNOW;
        case GROUND_GRASS:
            return rain ? PRINT_MUD : PRINT_GRASS;
        case GROUND_EARTH:
            return rain ? PRINT_MUD : PRINT_EARTH;
        default:
            return -1;
    }
}

static void add_print(struct MarioState *m, bool left, float ahead, float apart, bool round) {
    struct Surface *floor = m->floor;

    if (!configFootprints || floor == NULL || floor->normal.y < 0.2f || m->pos[1] > m->floorHeight + 20.0f || in_water(m)) {
        return;
    }
    float side = left ? 1.0f : -1.0f, x = sins(m->faceAngle[1]), z = coss(m->faceAngle[1]);
    const float *n = &floor->normal.x;
    // To the left of where he looks
    float px = m->pos[0] + x * ahead + z * side * apart, pz = m->pos[2] + z * ahead - x * side * apart;
    int kind = print_kind(m, px, pz);
    if (kind < 0) {
        return;
    }
    if (round) {
        side = 2.0f + 0.37f * (gGlobalTimer % 17); // Each one has another edge
    }
    // On the same place it replaces the one before, or they would get darker and darker
    int slot = sNext;
    for (int i = 0; i < MAX_PRINTS; i++) {
        float dx = sPrints[i].print.position[0] - px, dz = sPrints[i].print.position[2] - pz;
        if (sPrints[i].used && (sPrints[i].print.side == side || (round && sPrints[i].print.kind >= PRINT_ROUND)) && dx * dx + dz * dz < 15.0f * 15.0f) {
            slot = i;
            break;
        }
    }
    struct ScenePrint *p = &sPrints[slot].print;
    p->position[0] = px;
    p->position[2] = pz;
    p->position[1] = -(n[0] * p->position[0] + n[2] * p->position[2] + floor->originOffset) / n[1];
    // Toes point outwards a little, along the slope
    if (!round) {
        x += z * side * 0.13f, z -= x * side * 0.13f;
    }
    float y = -(n[0] * x + n[2] * z) / n[1], length = sqrtf(x * x + y * y + z * z);
    p->forward[0] = x / length, p->forward[1] = y / length, p->forward[2] = z / length;
    memcpy(p->normal, n, sizeof(p->normal));
    p->side = side;
    p->kind = kind + (round ? PRINT_ROUND : 0);
    sPrints[slot].age = 0;
    sPrints[slot].used = true;
    if (slot == sNext) {
        sNext = (sNext + 1) % MAX_PRINTS;
    }
}

// Powder snow, sand and dry earth fly up under his feet
static void puff(struct MarioState *m, float strength) {
    if (m->floor == NULL || m->pos[1] > m->floorHeight + 20.0f || in_water(m)) {
        return;
    }
    if (puddles_water_under(m) > 0.35f) {
        particles_burst(BURST_WATER, m->pos[0], m->floorHeight, m->pos[2], strength * 1.05f);
        puddles_add_ripple(m->pos[0], m->pos[2], 0.40f + 0.70f * strength);
        return;
    }
    if (puddles_mud_under(m) > 0.45f) {
        particles_burst(BURST_MUD, m->pos[0], m->floorHeight, m->pos[2], strength * 0.75f);
        return;
    }
    int kind = print_kind(m, m->pos[0], m->pos[2]);
    int burst = kind == PRINT_SNOW ? BURST_SNOW : kind == PRINT_SAND ? BURST_SAND : kind == PRINT_EARTH ? BURST_EARTH : -1;
    if (burst >= 0) {
        particles_burst(burst, m->pos[0], m->floorHeight, m->pos[2], strength);
    }
}

static s32 footstep_surface_of(struct MarioState *m) {
    if (m->flags & MARIO_METAL_CAP) {
        return STEP_SURF_METAL;
    }
    if (puddles_water_under(m) > 0.35f) {
        return STEP_SURF_WATER;
    }
    if (m->floor == NULL) {
        return STEP_SURF_NONE;
    }
    enum GroundKind g = ground_at(m->pos[0], m->floorHeight, m->pos[2]);
    if (g == GROUND_SNOW) {
        return STEP_SURF_SNOW;
    }
    if (g == GROUND_SAND) {
        return STEP_SURF_SAND;
    }
    if (g == GROUND_GRASS) {
        return STEP_SURF_GRASS;
    }
    switch (m->terrainSoundAddend >> 16) {
        case SOUND_TERRAIN_SNOW:
            return STEP_SURF_SNOW;
        case SOUND_TERRAIN_SAND:
            return STEP_SURF_SAND;
        case SOUND_TERRAIN_GRASS:
            return STEP_SURF_GRASS;
        case SOUND_TERRAIN_SPOOKY:
            return STEP_SURF_WOOD;
        default:
            break;
    }
    if (gCurrLevelNum == LEVEL_TTC) {
        return STEP_SURF_METAL;
    }
    if (gCurrLevelNum == LEVEL_BBH) {
        return STEP_SURF_WOOD;
    }
    return STEP_SURF_STONE;
}

void footprints_step(struct MarioState *m, bool left) {
    float speed = fabsf(m->forwardVel);
    if (puddles_water_under(m) > 0.35f) {
        // Even walking gently through a puddle splashes droplets and radiates ripples from each footstep
        float side = left ? 1.0f : -1.0f, sx = sins(m->faceAngle[1]), sz = coss(m->faceAngle[1]);
        float px = m->pos[0] + sx * 10.0f + sz * side * 12.0f;
        float pz = m->pos[2] + sz * 10.0f - sx * side * 12.0f;
        float s = fminf(speed / 32.0f, 1.0f);
        particles_burst(BURST_WATER, px, m->floorHeight, pz, 0.24f + 0.42f * s);
        puddles_add_ripple(px, pz, 0.38f + 0.48f * s);
    } else if (speed > 8.0f) {
        puff(m, 0.18f + 0.14f * fminf((speed - 8.0f) / 24.0f, 1.0f));
    }
    weather_footstep_sound(footstep_surface_of(m), 0.45f + 0.55f * fminf(speed / 32.0f, 1.0f));
    add_print(m, left, 10.0f, 13.0f, false);
    player_weather_step(m, fminf(speed / 32.0f, 1.0f));
}

void footprints_land(struct MarioState *m) {
    if (puddles_water_under(m) > 0.35f) {
        particles_burst(BURST_WATER, m->pos[0], m->floorHeight, m->pos[2], 0.95f);
        particles_burst(BURST_WATER, m->pos[0], m->floorHeight + 3.0f, m->pos[2], 1.25f);
        puddles_add_ripple(m->pos[0], m->pos[2], 1.05f);
    } else {
        puff(m, 0.7f);
    }
    weather_footstep_sound(footstep_surface_of(m), 1.25f);
    leaves_push(m->pos[0], m->floorHeight, m->pos[2], 120.0f, 0.6f);
    player_weather_step(m, 3.0f);
    if ((m->action & ACT_FLAG_DIVING) || m->action == ACT_SLIDE_KICK || m->action == ACT_SLIDE_KICK_SLIDE || m->action == ACT_BUTT_SLIDE_AIR
        || m->action == ACT_HOLD_BUTT_SLIDE_AIR || (m->action & ACT_FLAG_BUTT_OR_STOMACH_SLIDE)) {
        return; // Not on his feet
    }
    add_print(m, true, 18.0f, 21.0f, false);
    add_print(m, false, 18.0f, 21.0f, false);
}

static void add_crater(struct MarioState *m, int kind) {
    struct Surface *floor = m->floor;
    if (!configFootprints || floor == NULL || floor->normal.y < 0.2f || in_water(m)) {
        return;
    }
    if (kind != PRINT_SNOW && kind != PRINT_SAND) {
        return;
    }
    float px = m->pos[0], pz = m->pos[2];
    const float *n = &floor->normal.x;
    float x = sins(m->faceAngle[1]), z = coss(m->faceAngle[1]);
    float seed = 2.0f + 0.41f * (gGlobalTimer % 19);

    int slot = sNext;
    for (int i = 0; i < MAX_PRINTS; i++) {
        float dx = sPrints[i].print.position[0] - px, dz = sPrints[i].print.position[2] - pz;
        if (sPrints[i].used && sPrints[i].print.kind >= PRINT_CRATER && dx * dx + dz * dz < 35.0f * 35.0f) {
            slot = i;
            break;
        }
    }
    struct ScenePrint *p = &sPrints[slot].print;
    p->position[0] = px;
    p->position[2] = pz;
    p->position[1] = -(n[0] * px + n[2] * pz + floor->originOffset) / n[1];
    float y = -(n[0] * x + n[2] * z) / n[1], length = sqrtf(x * x + y * y + z * z);
    p->forward[0] = x / length, p->forward[1] = y / length, p->forward[2] = z / length;
    memcpy(p->normal, n, sizeof(p->normal));
    p->side = seed;
    p->kind = (float) (kind + PRINT_CRATER);
    sPrints[slot].age = 0;
    sPrints[slot].used = true;
    if (slot == sNext) {
        sNext = (sNext + 1) % MAX_PRINTS;
    }
}

void footprints_stuck_in_ground(struct MarioState *m, s32 stage) {
    if (m->floor == NULL || in_water(m)) {
        return;
    }
    float x = m->pos[0], y = m->floorHeight, z = m->pos[2];
    int kind = print_kind(m, x, z);
    bool isSnow = (kind == PRINT_SNOW) || ((m->terrainSoundAddend >> 16) == SOUND_TERRAIN_SNOW)
                  || gCurrLevelNum == LEVEL_CCM || gCurrLevelNum == LEVEL_SL;
    bool isSand = !isSnow && ((kind == PRINT_SAND) || ((m->terrainSoundAddend >> 16) == SOUND_TERRAIN_SAND));
    if (!isSnow && !isSand) {
        return;
    }
    int matKind = isSnow ? PRINT_SNOW : PRINT_SAND;

    if (stage == 0) {
        // Dramatic plunge impact: carve deep crater, blast radial snow shockwave & coat Mario in snow!
        add_crater(m, matKind);
        if (isSnow) {
            particles_burst(BURST_SNOW_PLUNGE, x, y + 3.0f, z, 1.35f);
            particles_burst(BURST_SNOW, x, y + 4.0f, z, 1.45f);
            player_weather_snow_bury(m, 0);
        } else {
            particles_burst(BURST_SAND, x, y + 4.0f, z, 1.55f);
            player_weather_snow_bury(m, 0);
        }
        weather_footstep_sound(isSnow ? STEP_SURF_SNOW : STEP_SURF_SAND, 1.6f);
    } else if (stage == 1) {
        // Wiggling/struggling inside the snow hole: lively puffs kicked out from the crater rim
        float ang = (float) (gGlobalTimer * 131 & 255) * (6.2831853f / 256.0f);
        float ox = cosf(ang) * 24.0f, oz = sinf(ang) * 24.0f;
        particles_burst(isSnow ? BURST_SNOW : BURST_SAND, x + ox, y + 6.0f, z + oz, 0.58f);
        player_weather_snow_bury(m, 1);
    } else if (stage == 2) {
        // Popping free out of the hole: triumphant upward snow fountain leaving the empty crater behind!
        add_crater(m, matKind);
        if (isSnow) {
            particles_burst(BURST_SNOW_POPOUT, x, y + 6.0f, z, 1.35f);
            particles_burst(BURST_SNOW, x, y + 10.0f, z, 1.10f);
        } else {
            particles_burst(BURST_SAND, x, y + 8.0f, z, 1.25f);
        }
        weather_footstep_sound(isSnow ? STEP_SURF_SNOW : STEP_SURF_SAND, 1.35f);
        player_weather_snow_bury(m, 2);
    } else if (stage == 3) {
        // Landing back on his feet beside the crater
        particles_burst(isSnow ? BURST_SNOW : BURST_SAND, x, y + 3.0f, z, 0.72f);
        add_print(m, true, 14.0f, 18.0f, false);
        add_print(m, false, 14.0f, 18.0f, false);
        weather_footstep_sound(isSnow ? STEP_SURF_SNOW : STEP_SURF_SAND, 1.0f);
    }
}

bool footprints_splashes(struct MarioState *m) {
    return gCanDrawParticles && (puddles_water_under(m) > 0.35f || puddles_mud_under(m) > 0.4f);
}

// Hard ground only has the stars and the dust of the original
void footprints_pound(struct MarioState *m) {
    if (m->floor == NULL || in_water(m)) {
        return;
    }
    float x = m->pos[0], y = m->floorHeight, z = m->pos[2];
    int kind = print_kind(m, x, z);
    leaves_push(x, y, z, 260.0f, 1.5f);
    if (puddles_water_under(m) > 0.35f) {
        // Dramatic radial crown of water exploding outward + wide expanding shockwave ripples on the puddle surface
        particles_burst(BURST_WATER, x, y, z, 1.05f);
        particles_burst(BURST_WATER, x, y + 2.0f, z, 1.50f);
        particles_burst(BURST_WATER, x, y + 4.0f, z, 1.90f);
        particles_burst(BURST_WATER, x + 16.0f, y + 1.0f, z - 12.0f, 1.20f);
        particles_burst(BURST_WATER, x - 16.0f, y + 1.0f, z + 12.0f, 1.20f);
        puddles_add_ripple(x, z, 1.70f);
        puddles_add_ripple(x + 8.0f, z - 6.0f, 1.15f);
    } else if (puddles_mud_under(m) > 0.4f) {
        for (int i = 0; i < 4; i++) {
            particles_burst(BURST_MUD, x, y, z, 0.85f + 0.45f * i);
        }
    } else if (kind == PRINT_GRASS || kind == PRINT_MUD) {
        if (ground_at(x, y, z) != GROUND_EARTH) {
            particles_burst(BURST_GRASS, x, y, z, 1.0f);
        }
        if (kind == PRINT_MUD) {
            particles_burst(BURST_MUD, x, y, z, 0.6f); // Wet earth below
        }
    } else {
        puff(m, 1.1f);
    }
    player_weather_pound(m);
    add_print(m, true, 0.0f, 0.0f, true);
}

// What of him is on the ground while he slides, or 0
static int slide_shape(struct MarioState *m) {
    switch (m->action) {
        case ACT_BUTT_SLIDE:
        case ACT_HOLD_BUTT_SLIDE:
        case ACT_STOMACH_SLIDE:
        case ACT_HOLD_STOMACH_SLIDE:
        case ACT_DIVE_SLIDE:
        case ACT_SLIDE_KICK_SLIDE:
            return PRINT_SLIDE;
        case ACT_CROUCH_SLIDE:
        case ACT_BRAKING:
        case ACT_TURNING_AROUND:
            return PRINT_SLIDE_FEET;
    }
    return 0;
}

// Whether there is a track already. If he goes on in about the same direction, where he comes from just now does not count.
static bool slid_here(float x, float y, float z, bool goes_on) {
    for (int i = 0; i < MAX_SLIDES; i++) {
        const struct ScenePrint *p = &sSlides[i].print;
        if (!sSlides[i].used || (goes_on && (i == sSlide || sSlides[i].age < 6)) || (sSlides[i].age >= 6 && p->strength < 0.5f)) {
            continue;
        }
        float d[3] = { x - p->position[0], y - p->position[1], z - p->position[2] }, along = 0, square = 0;
        for (int k = 0; k < 3; k++) {
            along += d[k] * p->forward[k];
            square += d[k] * d[k];
        }
        if (fabsf(along) < p->side && square - along * along < 20.0f * 20.0f) {
            return true;
        }
    }
    return false;
}

// Follows him as long as he slides. Pieces in the same direction are one.
static void update_slide(struct MarioState *m) {
    int shape = slide_shape(m), kind = -1;
    struct Surface *floor = m->floor;

    if (shape != 0 && floor != NULL && floor->normal.y > 0.2f && m->pos[1] <= m->floorHeight + 20.0f && !in_water(m)) {
        if (puddles_water_under(m) > 0.35f && fabsf(m->forwardVel) > 6.0f) {
            static int sWaterSlideTick;
            if (++sWaterSlideTick >= 3) {
                sWaterSlideTick = 0;
                float s = fminf(fabsf(m->forwardVel) / 36.0f, 1.0f);
                particles_burst(BURST_WATER, m->pos[0], m->floorHeight, m->pos[2], (shape == PRINT_SLIDE ? 0.55f : 0.38f) + 0.45f * s);
                puddles_add_ripple(m->pos[0], m->pos[2], 0.55f + 0.45f * s);
            }
        }
        if (configFootprints) {
            kind = print_kind(m, m->pos[0], m->pos[2]);
        }
    }
    struct ScenePrint *last = sSlide >= 0 ? &sSlides[sSlide].print : NULL;
    if (kind < 0 || (last != NULL && (int) last->kind != kind + shape)) {
        if (last != NULL) {
            last->ends += 2.0f;
        }
        sSlide = -1;
        last = NULL;
        sSlideTime = 0;
        if (kind < 0) {
            return;
        }
    }
    const float *n = &floor->normal.x;
    float to[3] = { m->pos[0], 0, m->pos[2] };
    to[1] = -(n[0] * to[0] + n[2] * to[2] + floor->originOffset) / n[1];
    if (sSlideTime++ == 0) {
        memcpy(sSlideFrom, to, sizeof(to));
        return;
    }
    float d[3] = { to[0] - sSlideFrom[0], to[1] - sSlideFrom[1], to[2] - sSlideFrom[2] };
    float length = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (length > 250.0f) {
        memcpy(sSlideFrom, to, sizeof(to)); // He was moved
        sSlideTime = 1;
        sSlide = -1;
        return;
    }
    // Sand, snow and the rest fly up where he is
    if (sSlideTime % 4 == 0 && length > 18.0f) {
        if (kind == PRINT_GRASS) {
            particles_burst(BURST_GRASS, to[0], to[1], to[2], 0.22f);
        } else {
            puff(m, shape == PRINT_SLIDE ? 0.42f : 0.26f);
        }
    }
    if (length < 14.0f) {
        return;
    }
    bool same = false;
    float bend = 0;
    if (last != NULL) {
        float along = 0, across = 0, flat = 0;
        const float *f = last->forward, *u = last->normal;
        const float right[3] = { u[1] * f[2] - u[2] * f[1], u[2] * f[0] - u[0] * f[2], u[0] * f[1] - u[1] * f[0] };
        for (int k = 0; k < 3; k++) {
            along += f[k] * d[k] / length;
            across += right[k] * d[k] / length;
            flat += u[k] * n[k];
        }
        same = along > 0.9995f && flat > 0.9995f && last->side < 220.0f;
        // Half of the angle, as the slope of the cut between them
        bend = along > -0.2f ? across / (1.0f + along) : 0.0f;
        if (flat >= 0.96f && fabsf(bend) < 0.55f && length < 64.0f * fabsf(bend)) {
            return; // Still too short for the cut
        }
        if (flat < 0.96f || fabsf(bend) > 0.55f || last->side < 28.0f * fabsf(bend)) {
            last->ends += 2.0f;
            last = NULL;
            bend = 0;
        }
    }
    if (same && last != NULL) {
        last->side += 0.5f * length;
        for (int k = 0; k < 3; k++) {
            last->position[k] += 0.5f * d[k];
        }
        sSlides[sSlide].age = 0;
    } else if (slid_here(0.5f * (sSlideFrom[0] + to[0]), 0.5f * (sSlideFrom[1] + to[1]), 0.5f * (sSlideFrom[2] + to[2]), last != NULL)) {
        // Back over the same way, which would only make it darker
        if (last != NULL) {
            last->ends += 2.0f;
        }
        sSlide = -1;
    } else {
        struct ScenePrint *p = &sSlides[sNextSlide].print;
        float along = last != NULL ? fmodf(last->along + 2.0f * last->side, 4096.0f) : 0.0f;
        if (last != NULL) {
            last->cut[1] = -bend;
        }
        memset(p, 0, sizeof(*p));
        // Along the ground, also where it has just changed
        float up = (d[0] * n[0] + d[1] * n[1] + d[2] * n[2]), square = 0;
        for (int k = 0; k < 3; k++) {
            p->forward[k] = d[k] - up * n[k];
            square += p->forward[k] * p->forward[k];
        }
        square = sqrtf(square);
        for (int k = 0; k < 3; k++) {
            p->position[k] = 0.5f * (sSlideFrom[k] + to[k]);
            p->forward[k] /= fmaxf(square, 0.001f);
        }
        memcpy(p->normal, n, sizeof(p->normal));
        p->kind = kind + shape;
        p->side = 0.5f * length;
        p->cut[0] = bend;
        p->along = along;
        p->ends = last != NULL ? 0.0f : 1.0f;
        sSlides[sNextSlide].age = 0;
        sSlides[sNextSlide].used = true;
        sSlide = sNextSlide;
        sNextSlide = (sNextSlide + 1) % MAX_SLIDES;
    }
    memcpy(sSlideFrom, to, sizeof(to));
}

// Blades that he slid over stand up again after some seconds
static void flatten_grass(const struct ScenePrint *p, int age) {
    int kind = (int) p->kind % 8;
    float k = 1.0f - age / (7.0f * UPDATES_PER_SECOND);
    if (k <= 0.0f || (kind != PRINT_GRASS && kind != PRINT_MUD) || p->kind >= PRINT_SLIDE_FEET) {
        return;
    }
    int slot = gSceneEffects.num_flat_tracks;
    if (slot == MAX_FLAT_TRACKS) {
        slot = 0;
        for (int i = 1; i < MAX_FLAT_TRACKS; i++) {
            slot = gSceneEffects.flat_tracks[i].to[3] < gSceneEffects.flat_tracks[slot].to[3] ? i : slot;
        }
        if (gSceneEffects.flat_tracks[slot].to[3] >= k) {
            return;
        }
    } else {
        gSceneEffects.num_flat_tracks++;
    }
    struct FlatTrack *track = &gSceneEffects.flat_tracks[slot];
    for (int i = 0; i < 3; i++) {
        track->from[i] = p->position[i] - p->forward[i] * p->side;
        track->to[i] = p->position[i] + p->forward[i] * p->side;
    }
    track->from[3] = 34.0f;
    track->to[3] = k;
}

// Clear at first, and then less and less until nothing is left
static float strength_left(float t) {
    float left = t < 0.25f ? 1.0f : (1.0f - t) / 0.75f;
    return left * left * (3.0f - 2.0f * left);
}

void footprints_update(struct MarioState *m) {
    if (gCurrLevelNum != sLevel || gCurrAreaIndex != sArea) {
        sLevel = gCurrLevelNum;
        sArea = gCurrAreaIndex;
        memset(sPrints, 0, sizeof(sPrints));
        memset(sSlides, 0, sizeof(sSlides));
        sSlide = -1;
        sSlideTime = 0;
    }

    puddles_update_ripples();
    update_slide(m);

    int count = 0;
    for (int i = 0; i < MAX_PRINTS; i++) {
        if (!sPrints[i].used) {
            continue;
        }
        float lifeScale = sPrints[i].print.kind >= PRINT_CRATER ? 1.55f : 1.0f;
        float t = sPrints[i].age++ / (sLifetimes[(int) sPrints[i].print.kind % PRINT_ROUND] * lifeScale * UPDATES_PER_SECOND);
        if (t >= 1.0f || !configFootprints) {
            sPrints[i].used = false;
            continue;
        }
        float left = strength_left(t);
        // The oldest are already almost gone when their place is needed again
        int newer = (sNext - 1 - i + MAX_PRINTS) % MAX_PRINTS;
        left *= MIN((MAX_PRINTS - newer) / 60.0f, 1.0f);
        sPrints[i].print.strength = left;
        gSceneEffects.prints[count++] = sPrints[i].print;
    }
    gSceneEffects.num_flat_tracks = 0;
    for (int i = 0; i < MAX_SLIDES; i++) {
        if (!sSlides[i].used) {
            continue;
        }
        float t = sSlides[i].age++ / (sLifetimes[(int) sSlides[i].print.kind % 8] * UPDATES_PER_SECOND);
        if (t >= 1.0f || !configFootprints) {
            sSlides[i].used = false;
            sSlide = i == sSlide ? -1 : sSlide;
            continue;
        }
        int newer = (sNextSlide - 1 - i + MAX_SLIDES) % MAX_SLIDES;
        sSlides[i].print.strength = strength_left(t) * MIN((MAX_SLIDES - newer) / 60.0f, 1.0f);
        flatten_grass(&sSlides[i].print, sSlides[i].age);
        gSceneEffects.prints[count++] = sSlides[i].print;
    }
    gSceneEffects.num_prints = count;
}
