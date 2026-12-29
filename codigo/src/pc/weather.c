// Weather and ambient particles, chosen to suit each level: it only snows where there is snow, it only
// rains where there is open sky and a mild climate, the desert gets some blown sand and the volcano embers.

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "sm64.h"
#include "engine/math_util.h"
#include "engine/surface_collision.h"
#include "game/area.h"
#include "game/ingame_menu.h"
#include "game/level_update.h"
#include "game/object_list_processor.h"

#include "controls.h"
#include "daytime.h"
#include "graphics_options.h"
#include "particles.h"
#include "weather.h"

extern s16 gMenuMode;

// Values of configWeather
#define WEATHER_AUTO 0
#define WEATHER_OFF 1

enum WeatherKind { WEATHER_NONE, WEATHER_RAIN, WEATHER_SNOW, WEATHER_SAND, WEATHER_EMBERS, WEATHER_SKY, WEATHER_CAVE };

struct LevelWeather {
    s16 level;
    s16 area; // 0 = all
    u8 kind;
    u8 amount;    // Percent
    u8 leaves;    // Leaves blown by the wind
    u8 constant;  // Doesn't come and go in showers
    f32 wind;     // Units per frame
    u8 haze[3];
    f32 hazeDistance; // Where the haze gets thick. 0 = no haze
};

static const struct LevelWeather sLevelWeather[] = {
    // Mild climate and open sky
    { LEVEL_CASTLE_GROUNDS,   0, WEATHER_RAIN,   70,  14, FALSE, 5.0f,  { 178, 203, 224 }, 16000 },
    { LEVEL_CASTLE_COURTYARD, 0, WEATHER_RAIN,   60,  8,  FALSE, 3.0f,  { 150, 165, 190 }, 14000 },
    { LEVEL_BOB,              1, WEATHER_RAIN,   70,  14, FALSE, 6.0f,  { 184, 208, 226 }, 19000 },
    { LEVEL_WF,               1, WEATHER_RAIN,   70,  12, FALSE, 9.0f,  { 184, 206, 226 }, 17000 },
    { LEVEL_THI,              1, WEATHER_RAIN,   70,  12, FALSE, 7.0f,  { 184, 208, 224 }, 19000 },
    { LEVEL_THI,              2, WEATHER_RAIN,   70,  12, FALSE, 7.0f,  { 184, 208, 224 }, 19000 },
    { LEVEL_TTM,              1, WEATHER_RAIN,   80,  10, FALSE, 11.0f, { 190, 204, 218 }, 15000 },
    { LEVEL_WDW,              1, WEATHER_RAIN,   80,  0,  FALSE, 5.0f,  { 160, 180, 195 }, 15000 },
    // Stormy sea and haunted night
    { LEVEL_JRB,              1, WEATHER_RAIN,   100, 0,  TRUE,  12.0f, { 118, 136, 150 }, 9000 },
    { LEVEL_BBH,              1, WEATHER_RAIN,   70,  8,  TRUE,  8.0f,  { 34, 38, 62 },    9000 },
    // Snow: dynamic alpine cycles (clear crisp sunshine, light snowfall & mountain flurries)
    { LEVEL_CCM,              1, WEATHER_SNOW,   75,  0,  FALSE, 7.0f,  { 206, 218, 232 }, 13000 },
    { LEVEL_SL,               1, WEATHER_SNOW,   100, 0,  FALSE, 14.0f, { 210, 222, 236 }, 11000 },
    // Desert: hot and dry, with a light wind; area 2 (inside the pyramid) gets mystical floating dust
    { LEVEL_SSL,              1, WEATHER_SAND,   55,  0,  TRUE,  11.0f, { 224, 188, 132 }, 11000 },
    { LEVEL_SSL,              2, WEATHER_CAVE,   70,  0,  TRUE,  1.0f,  { 96,  78,  52  }, 13000 },
    // Volcano
    { LEVEL_LLL,              1, WEATHER_EMBERS, 100, 0,  TRUE,  3.0f,  { 116, 44, 22 },   15000 },
    { LEVEL_LLL,              2, WEATHER_EMBERS, 100, 0,  TRUE,  1.0f,  { 116, 40, 18 },   10000 },
    { LEVEL_BITFS,            0, WEATHER_EMBERS, 80,  0,  TRUE,  4.0f,  { 112, 40, 24 },   20000 },
    { LEVEL_BOWSER_2,         0, WEATHER_EMBERS, 80,  0,  TRUE,  2.0f,  { 112, 40, 24 },   20000 },
    // Above the clouds
    { LEVEL_RR,               0, WEATHER_SKY,    100, 0,  TRUE,  45.0f, { 190, 208, 236 }, 24000 },
    { LEVEL_BITS,             0, WEATHER_SKY,    100, 0,  TRUE,  45.0f, { 188, 190, 226 }, 26000 },
    { LEVEL_WMOTR,            0, WEATHER_SKY,    80,  0,  TRUE,  40.0f, { 196, 214, 240 }, 30000 },
    { LEVEL_TOTWC,            0, WEATHER_SKY,    80,  0,  TRUE,  35.0f, { 200, 216, 240 }, 26000 },
    // Subterranean caves: drifting mineral spores, subtle ceiling water drips & echoing acoustics
    { LEVEL_HMC,              0, WEATHER_CAVE,   85,  0,  TRUE,  1.0f,  { 40, 48, 46 },    14000 },
    { LEVEL_COTMC,            0, WEATHER_CAVE,   90,  0,  TRUE,  1.2f,  { 38, 54, 52 },    13500 },
};

#define MAX_DROPS 1500
#define MAX_SPLASHES 220
#define MAX_LEAVES 48
#define COORD_SCALE 8.0f // Vertices are integers, so draw in 1/8 units around the camera

struct Particle {
    Vec3f pos;
    Vec3f vel;
    f32 floorY; // Falls until here: the ground, a roof or water
    f32 size;
    f32 phase;
    s16 age;
    s16 life;
};

static struct Particle sParticles[MAX_DROPS];
static struct Particle sLeaves[MAX_LEAVES];
static struct Particle sSplashes[MAX_SPLASHES];
static s32 sNextSplash;
static s32 sActiveKind = WEATHER_NONE;
static s16 sActiveLevel, sActiveArea;
static u32 sTime; // In frames
static s32 sSunnyStartFrames = 30 * 45; // First 45s at Castle Grounds start bright & sunny, then weather turns dynamic!
static f32 sIntensity;
static volatile f32 sRainVolume, sWindVolume, sShelterTarget;
static volatile f32 sBirdsVolume, sCricketsVolume, sEmbersVolume, sUnderwaterTarget;
static volatile f32 sOceanVolume, sGlacialVolume, sSpookyVolume, sCaveDripVolume;
static volatile f32 sThunderTrigger, sReverbTarget;
static volatile s32 sStepSurfTrigger;
static volatile f32 sStepStrengthTrigger;
static s32 sLightningCooldown, sFlashTimer, sThunderDelay;
static f32 sThunderStrength;

// The game's random numbers must not be disturbed, so use separate ones
static u32 sSeed = 0x12345678;
static f32 rnd(void) {
    sSeed ^= sSeed << 13;
    sSeed ^= sSeed >> 17;
    sSeed ^= sSeed << 5;
    return (sSeed >> 8) / 16777216.0f;
}
static f32 rnd_range(f32 lo, f32 hi) {
    return lo + (hi - lo) * rnd();
}

static const struct LevelWeather *current_weather(void) {
    for (size_t i = 0; i < ARRAY_COUNT(sLevelWeather); i++) {
        const struct LevelWeather *w = &sLevelWeather[i];
        if (w->level == gCurrLevelNum && (w->area == 0 || w->area == gCurrAreaIndex)) {
            return w;
        }
    }
    return NULL;
}

// The rooms of the haunted house are in the same area as its garden, which is room 13
#define BBH_ROOM_OUTSIDE 13

static f32 sOutside = 1.0f; // 0 in a room, with something in between for a moment at the door

static void update_outside(void) {
    static s16 level, area;
    static s32 inside;

    if (level != gCurrLevelNum || area != gCurrAreaIndex) {
        level = gCurrLevelNum;
        area = gCurrAreaIndex;
        inside = FALSE;
        sOutside = 1.0f;
    }
    if (gCurrLevelNum != LEVEL_BBH) {
        inside = FALSE;
    } else if (gMarioCurrentRoom != 0) {
        inside = gMarioCurrentRoom != BBH_ROOM_OUTSIDE;
    }
    // At once on the way in: it must not rain in the room
    sOutside = inside ? 0.0f : MIN(sOutside + 0.05f, 1.0f);
}

s32 weather_replaces_original_snow(void) {
    const struct LevelWeather *w = current_weather();
    return configWeather != WEATHER_OFF && w != NULL && w->kind == WEATHER_SNOW;
}

static void vec3f_dif(Vec3f dest, Vec3f a, Vec3f b) {
    for (s32 i = 0; i < 3; i++) {
        dest[i] = a[i] - b[i];
    }
}

static f32 clamp01(f32 x) {
    return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;
}

// How strong the weather gets in automatic mode. 0 to 1. Rain has rules of its own.
static const struct { f32 calm, strong; } sRange[] = {
    [WEATHER_NONE] = { 0.0f, 0.0f },
    [WEATHER_RAIN] = { 0.0f, 1.0f },
    [WEATHER_SNOW] = { 0.0f, 1.0f },   // From clear alpine skies to gentle snow & winter flurries
    [WEATHER_SAND] = { 0.10f, 0.50f }, // Never a sandstorm
    [WEATHER_EMBERS] = { 0.4f, 1.0f },
    [WEATHER_SKY] = { 0.35f, 1.0f },
    [WEATHER_CAVE] = { 0.55f, 0.90f },
};

static f32 slow_noise(f32 t, u32 seed) {
    f32 v[2], f = t - floorf(t);
    for (s32 i = 0; i < 2; i++) {
        u32 h = ((u32) floorf(t) + i) * 0x9E3779B1u + seed * 0x85EBCA6Bu;
        h = (h ^ (h >> 15)) * 0x2C1B3C6Du;
        h = (h ^ (h >> 12)) * 0x297A2D39u;
        v[i] = (h >> 16) / 65535.0f;
    }
    f = f * f * (3.0f - 2.0f * f);
    return v[0] + (v[1] - v[0]) * f;
}

// Deterministic weather intensity evaluation at an arbitrary simulation frame (used both live and for HUD forecast!)
static f32 intensity_at_frame(const struct LevelWeather *w, u32 frameTime, s32 sunnyFramesLeft) {
    static const f32 fixed[] = { 0.0f, 0.0f, 0.4f, 0.75f, 1.0f };

    if (w == NULL || configWeather == WEATHER_OFF || (w->kind == WEATHER_RAIN && !configRain)) {
        return 0.0f;
    }
    if (configWeather != WEATHER_AUTO) {
        return fixed[configWeather <= 4 ? configWeather : 3];
    }

    f32 strength = slow_noise(frameTime / (30.0f * 45.0f), w->level);
    if (w->kind == WEATHER_RAIN) {
        if (w->constant) {
            return 0.35f + 0.65f * strength; // Always bad weather
        }
        if (gCurrCreditsEntry != NULL || (gMarioState != NULL && gMarioState->action == ACT_INTRO_CUTSCENE)) {
            return 0.0f; // The story begins and ends on a sunny day
        }
        if (w->level == LEVEL_CASTLE_GROUNDS && sunnyFramesLeft > 0) {
            return 0.0f; // Always begin at the Castle on a bright, sunny, dry day!
        }
        return clamp01((strength - 0.45f) / 0.4f); // Dry about half of the time
    }
    if (w->kind == WEATHER_SNOW) {
        // Dynamic alpine weather: clear crisp sunny/starry periods (~35-42%), gentle snow, and snowy flurries
        f32 clearCutoff = (w->level == LEVEL_CCM) ? 0.42f : 0.34f;
        return clamp01((strength - clearCutoff) / 0.48f);
    }
    return sRange[w->kind].calm + (sRange[w->kind].strong - sRange[w->kind].calm) * strength;
}

// The weather of a level right now. It changes dynamically over ~45 seconds per cycle, uniquely per level.
static f32 target_intensity(const struct LevelWeather *w) {
    return intensity_at_frame(w, sTime, sSunnyStartFrames);
}

static f32 cloud_cover_at_frame(const struct LevelWeather *w, u32 frameTime, s32 sunnyFramesLeft, f32 inten) {
    if (w == NULL || !configClouds || configWeather == WEATHER_OFF) {
        return 0.0f;
    }
    if (w->kind == WEATHER_RAIN) {
        if (w->constant) {
            return 1.0f;
        }
        if (gCurrCreditsEntry != NULL || (gMarioState != NULL && gMarioState->action == ACT_INTRO_CUTSCENE)) {
            return 0.55f;
        }
        if (w->level == LEVEL_CASTLE_GROUNDS && configWeather == WEATHER_AUTO && sunnyFramesLeft > 0) {
            return 0.0f;
        }
        f32 skyNoise = slow_noise(frameTime / (30.0f * 65.0f), (u32) w->level + 73u);
        f32 cov = clamp01((skyNoise - 0.34f) / 0.48f);
        return MAX(cov, clamp01(inten * 1.5f));
    }
    if (w->kind == WEATHER_SNOW) {
        f32 skyNoise = slow_noise(frameTime / (30.0f * 65.0f), (u32) w->level + 73u);
        f32 cov = clamp01((skyNoise - 0.36f) / 0.48f);
        return MAX(cov, clamp01(inten * 1.4f));
    }
    if (w->kind == WEATHER_SAND) {
        f32 skyNoise = slow_noise(frameTime / (30.0f * 85.0f), (u32) w->level + 73u);
        return clamp01((skyNoise - 0.58f) / 0.38f) * 0.65f;
    }
    return w->kind != WEATHER_NONE && w->kind != WEATHER_CAVE ? 0.70f : 0.0f;
}

void weather_get_forecast(s32 outIcons[3]) {
    const struct LevelWeather *w = current_weather();
    const struct SceneEffects *sc = &gSceneEffects;
    static const f32 offsets[3] = { 0.0f, 38.0f, 76.0f };

    for (s32 slot = 0; slot < 3; slot++) {
        bool isNight = false, isSunset = false;
        if (sc->vista_level == 10 || sc->vista_level == 11) {
            isNight = true;
        } else if (sc->day.active) {
            if (slot == 0) {
                isNight = sc->day.night > 0.45f;
                isSunset = !isNight && sc->day.sun[1] < 0.24f && sc->day.own_haze > 0.35f;
            } else {
                daytime_get_phase_ahead(offsets[slot], &isNight, &isSunset);
            }
        }

        u32 ft = sTime + (u32) (offsets[slot] * 30.0f);
        s32 sunnyLeft = sSunnyStartFrames - (s32) (offsets[slot] * 30.0f);
        f32 inten = (slot == 0) ? sIntensity : intensity_at_frame(w, ft, sunnyLeft);
        f32 cover = (slot == 0) ? sc->cloud_cover : cloud_cover_at_frame(w, ft, sunnyLeft, inten);
        f32 clouds = (slot == 0) ? sc->clouds : clamp01(inten * 1.5f);
        s32 icon = WFORECAST_SUN;

        if (w != NULL && w->kind == WEATHER_SNOW && inten > 0.08f) {
            icon = WFORECAST_SNOW;
        } else if (w != NULL && w->kind == WEATHER_SAND && inten > 0.08f) {
            icon = WFORECAST_SAND;
        } else if (w != NULL && w->kind == WEATHER_RAIN && inten > 0.08f) {
            icon = (inten >= 0.56f || (slot == 0 && sc->storm >= 0.52f)) ? WFORECAST_STORM : WFORECAST_RAIN;
        } else if (slot == 0 && !isNight && sc->wetness > 0.14f && sc->clouds < 0.48f && sc->day.sun[1] > 0.08f) {
            icon = WFORECAST_RAINBOW;
        } else if (slot == 0 && sc->haze_density > 0.00013f && sc->clouds < 0.55f && !isNight && !isSunset) {
            icon = WFORECAST_FOG;
        } else if (clouds >= 0.58f || cover >= 0.72f) {
            icon = WFORECAST_CLOUDY;
        } else if (isNight) {
            icon = WFORECAST_MOON;
        } else if (isSunset) {
            icon = WFORECAST_SUNSET;
        } else if (cover >= 0.32f) {
            icon = WFORECAST_PARTLY_CLOUDY;
        } else {
            icon = WFORECAST_SUN;
        }
        outIcons[slot] = icon;
    }
}

// They come before the rain, stay for a while after it, and also clear naturally into cloudless skies
static void update_clouds(const struct LevelWeather *w) {
    static s16 level, area;
    f32 target = 0.0f, coverTarget = 0.0f;
    f32 wind = w != NULL && configWind ? w->wind * (0.55f + 0.6f * sIntensity) : 3.0f;

    if (w != NULL && w->kind == WEATHER_RAIN) {
        f32 coming = !w->constant && configWeather == WEATHER_AUTO && configRain && target_intensity(w) > 0.0f ? 0.8f : 0.0f;
        target = MAX(clamp01(sIntensity * 1.7f), coming);
        if (configClouds && configWeather != WEATHER_OFF) {
            if (w->constant) {
                coverTarget = 1.0f;
            } else if (gCurrCreditsEntry != NULL || (gMarioState != NULL && gMarioState->action == ACT_INTRO_CUTSCENE)) {
                coverTarget = 0.55f;
            } else if (w->level == LEVEL_CASTLE_GROUNDS && configWeather == WEATHER_AUTO && sSunnyStartFrames > 0) {
                coverTarget = 0.0f; // Bright clear sunny blue sky at the Castle on game start!
            } else {
                // Cycles naturally between completely clear cloudless skies (~35%), light wisps, and partly cloudy
                f32 skyNoise = slow_noise(sTime / (30.0f * 65.0f), (u32) w->level + 73u);
                coverTarget = clamp01((skyNoise - 0.34f) / 0.48f);
                coverTarget = MAX(coverTarget, MAX(coming, clamp01(sIntensity * 1.5f)));
            }
        }
    } else if (w != NULL && w->kind == WEATHER_SNOW) {
        f32 coming = configWeather == WEATHER_AUTO && target_intensity(w) > 0.05f ? 0.55f : 0.0f;
        target = MAX(clamp01(sIntensity * 1.35f), coming) * 0.85f;
        if (configClouds && configWeather != WEATHER_OFF) {
            // Cycles naturally between crystal-clear cloudless alpine skies, soft clouds & snowy overcast
            f32 skyNoise = slow_noise(sTime / (30.0f * 65.0f), (u32) w->level + 73u);
            coverTarget = clamp01((skyNoise - 0.36f) / 0.48f);
            coverTarget = MAX(coverTarget, MAX(coming, clamp01(sIntensity * 1.4f)));
        }
    } else if (w != NULL && w->kind == WEATHER_SAND) {
        if (configClouds && configWeather != WEATHER_OFF) {
            // Mostly clear cloudless desert sky with occasional thin high clouds
            f32 skyNoise = slow_noise(sTime / (30.0f * 85.0f), (u32) w->level + 73u);
            coverTarget = clamp01((skyNoise - 0.58f) / 0.38f) * 0.65f;
        }
    } else if (w != NULL && w->kind != WEATHER_NONE && configClouds && configWeather != WEATHER_OFF) {
        coverTarget = 0.70f;
    }

    if (level != gCurrLevelNum || area != gCurrAreaIndex) {
        level = gCurrLevelNum;
        area = gCurrAreaIndex;
        gSceneEffects.clouds = -1.0f;
    }
    if (gSceneEffects.clouds < 0.0f) {
        gSceneEffects.clouds = clamp01(w != NULL && target_intensity(w) > 0.0f && w->kind == WEATHER_RAIN ? target_intensity(w) * 1.7f : target);
        gSceneEffects.cloud_cover = coverTarget;
    } else if (gMenuMode == MENU_MODE_NONE) {
        f32 difference = target - gSceneEffects.clouds;
        gSceneEffects.clouds += difference > 0.006f ? 0.006f : difference < -0.003f ? -0.003f : difference;
        f32 coverDiff = coverTarget - gSceneEffects.cloud_cover;
        gSceneEffects.cloud_cover += coverDiff > 0.0025f ? 0.0025f : coverDiff < -0.0025f ? -0.0025f : coverDiff;
    }

    f32 speed = gMenuMode == MENU_MODE_NONE ? 0.0010f + 0.00013f * MIN(wind, 30.0f) : 0.0f;
    gSceneEffects.cloud_step[0] = speed;
    gSceneEffects.cloud_step[1] = speed * 0.35f;
    gSceneEffects.cloud_travel[0] += speed;
    gSceneEffects.cloud_travel[1] += speed * 0.35f;
    gSceneEffects.sky_turn_step = speed * 3000.0f;
    gSceneEffects.sky_turn = fmodf(gSceneEffects.sky_turn + gSceneEffects.sky_turn_step, 65536.0f);
}

/* Puddles and mud */

// For each update. In heavy rain the hollows are full after half a minute. The water is gone a minute
// after the rain, and the mud after three.
#define FILLS 0.0011f
#define DRAINS 0.00042f
#define SOAKS 0.0016f
#define DRIES 0.00019f

static f32 sPuddles, sMud;

static void step_puddles(f32 rain, f32 updates) {
    f32 full = clamp01(rain * 1.4f), soaked = clamp01(rain * 1.7f);

    sPuddles = sPuddles < full ? MIN(sPuddles + FILLS * rain * updates, full) : MAX(sPuddles - DRAINS * updates, full);
    sMud = sMud < soaked ? MIN(sMud + SOAKS * rain * updates, soaked) : MAX(sMud - DRIES * updates, soaked);
    sMud = MAX(sMud, sPuddles);
}

static void update_puddles(const struct LevelWeather *w, s32 arrives, s32 paused) {
    // Only the surfaces made of photographs can show them
    if (w == NULL || w->kind != WEATHER_RAIN || configWeather == WEATHER_OFF || !configPuddles || !gCanDrawPuddles || strcmp(configTexturePack, "original") == 0
        || (configWeather == WEATHER_AUTO && w->level == LEVEL_CASTLE_GROUNDS && sSunnyStartFrames > 0)) {
        sPuddles = sMud = 0.0f;
    } else if (arrives) {
        // What it was like here in the minutes before
        u32 now = sTime;
        sPuddles = sMud = 0.0f;
        for (s32 seconds = 300; seconds > 0; seconds--) {
            sTime = now > (u32) seconds * 30 ? now - seconds * 30 : 1;
            step_puddles(target_intensity(w), 30.0f);
        }
        sTime = now;
    } else if (!paused) {
        step_puddles(sIntensity, 1.0f);
    }
    gSceneEffects.chosen_pools = gCurrLevelNum == LEVEL_CASTLE_GROUNDS;
    gSceneEffects.puddles = sPuddles * sOutside;
    gSceneEffects.mud = sMud * sOutside;
}

s32 weather_keeps_butterflies_away(void) {
    const struct LevelWeather *w = current_weather();
    return w != NULL && w->kind == WEATHER_RAIN && sOutside > 0.0f && (sIntensity > 0.03f || target_intensity(w) > 0.0f);
}

static f32 towards(f32 from, f32 to, f32 step) {
    return from < to ? MIN(from + step, to) : MAX(from - step, to);
}

// They only open in the sun: they close when the clouds come, hang in the rain, and sleep at night
static void update_flowers(const struct LevelWeather *w) {
    static s16 level, area;
    s32 rains = w != NULL && w->kind == WEATHER_RAIN;
    f32 open = (rains && (sIntensity > 0.03f || gSceneEffects.clouds > 0.6f)) || gSceneEffects.day.night > 0.5f ? 0.0f : 1.0f;
    f32 droop = rains ? clamp01(sIntensity * 1.6f) : 0.0f;
    s32 arrives = level != gCurrLevelNum || area != gCurrAreaIndex;

    level = gCurrLevelNum;
    area = gCurrAreaIndex;
    if (arrives || gMenuMode == MENU_MODE_NONE) {
        gSceneEffects.flowers = towards(gSceneEffects.flowers, open, arrives ? 1.0f : 1.0f / 260.0f);
        gSceneEffects.droop = towards(gSceneEffects.droop, droop, arrives ? 1.0f : 1.0f / 260.0f);
    }
}

void weather_reset_new_session(void) {
    sSunnyStartFrames = 30 * 45;
    sIntensity = 0.0f;
    sPuddles = sMud = 0.0f;
}

void weather_update_scene_effects(void) {
    if (sTime == 0) {
        // Vary the later weather cycle each time the game starts, while sSunnyStartFrames guarantees a sunny Castle start!
        sTime = 1 + ((u32) time(NULL) * 7919u) % (30 * 3600 * 6);
    }
    if (gMarioObject == NULL) {
        gSceneEffects.valid = FALSE; // Title screen, file select or star select
    }
    if (gMarioObject != NULL) {
        vec3f_copy(gSceneEffects.player, gMarioObject->header.gfx.pos);
        gSceneEffects.player[1] += 75.0f;
    }
    const struct LevelWeather *w = current_weather();
    update_outside();
    update_clouds(w);
    update_flowers(w);
    f32 rain = (w != NULL && w->kind == WEATHER_RAIN) ? sIntensity * sOutside : 0.0f;
    // Heavy snow, sand and rain hide what is far away (clamped >= 0 so clear alpine days stay crisp without negative haze)
    f32 thick = w == NULL ? 0.0f : w->kind == WEATHER_RAIN ? rain
                : w->kind == WEATHER_SNOW ? clamp01(1.45f * sIntensity - 0.30f)
                : w->kind == WEATHER_SAND ? clamp01(1.5f * sIntensity - 0.50f) : 0.0f;

    gSceneEffects.wetness = clamp01(rain * 1.3f);
    {
        // As dark as the sky, which is almost closed with little rain already
        f32 open = 1.0f - clamp01(gSceneEffects.clouds);
        gSceneEffects.storm = configClouds && gCanDrawClouds && w != NULL && w->kind == WEATHER_RAIN ? (1.0f - open * open) * sOutside : 0.0f;
    }
    gSceneEffects.haze_density = 0.0f;
    gSceneEffects.wind = w != NULL ? 0.12f : 0.0f; // If there is no weather
    if (w != NULL && configWeather != WEATHER_OFF) {
        gSceneEffects.wind = clamp01(w->wind * (0.55f + 0.6f * sIntensity) / 40.0f) * 0.9f + 0.1f;
    }
    gSceneEffects.wind *= sOutside;
    if (!configWind) {
        gSceneEffects.wind = 0.0f;
    }
    gSceneEffects.snow = w != NULL && w->kind == WEATHER_SNOW ? (configWeather == WEATHER_OFF ? 0.6f : 0.6f + 0.4f * sIntensity) : 0.0f;
    gSceneEffects.dust = w != NULL && w->kind == WEATHER_SAND && configWeather != WEATHER_OFF ? sIntensity : 0.0f;
    gSceneEffects.open_sky = w != NULL && w->kind != WEATHER_NONE && w->kind != WEATHER_CAVE && sOutside > 0.0f;
    for (s32 i = 0; i < 3; i++) {
        gSceneEffects.haze_color[i] = 0.16f; // Dark, indoors
    }
    if (w != NULL && w->hazeDistance > 0.0f && sOutside > 0.0f) {
        // Rain makes the haze closer and greyer
        f32 grey = (w->haze[0] + w->haze[1] + w->haze[2]) / 3.0f * 0.82f;
        for (s32 i = 0; i < 3; i++) {
            gSceneEffects.haze_color[i] = (w->haze[i] + (grey - w->haze[i]) * 0.7f * rain) / 255.0f;
        }
        gSceneEffects.haze_density = (configFarView ? 0.68f + 1.0f * thick : 1.0f + 0.7f * thick) / w->hazeDistance;
        daytime_tint_haze();
        if (sFlashTimer > 0 && !gSceneEffects.underwater) {
            static const f32 flashCurve[12] = { 0.0f, 0.08f, 0.16f, 0.28f, 0.44f, 0.72f, 0.92f, 0.65f, 0.24f, 0.85f, 1.00f, 0.55f };
            static const f32 boltTint[3] = { 0.88f, 0.94f, 1.15f };
            f32 flash = flashCurve[sFlashTimer < 12 ? sFlashTimer : 11] * sOutside;
            for (s32 i = 0; i < 3; i++) {
                gSceneEffects.haze_color[i] = MIN(gSceneEffects.haze_color[i] + flash * 0.52f * boltTint[i], 1.0f);
            }
        }
    }
    daytime_update_atmosphere();
}

/* Particles */

// Highest floor under a point high above: rain and snow don't get through roofs
static f32 landing_height(f32 x, f32 y, f32 z) {
    struct Surface *floor;
    f32 floorY = find_floor(x, y, z, &floor);
    f32 waterY = find_water_level(x, z);

    return waterY > floorY ? waterY : floorY;
}

struct Box {
    Vec3f center;
    f32 radius;
    f32 height; // Half of it
};

static void spawn_particle(struct Particle *p, s32 kind, const struct Box *box, f32 wind, s32 anywhere) {
    f32 windX = configWind ? wind : wind * 0.1f;

    p->pos[0] = box->center[0] + rnd_range(-box->radius, box->radius);
    p->pos[2] = box->center[2] + rnd_range(-box->radius, box->radius);
    p->pos[1] = box->center[1] + rnd_range(-box->height, box->height);
    p->phase = rnd() * 6.28f;
    p->age = 0;
    p->life = 0x7FFF;
    p->floorY = -20000.0f;

    switch (kind) {
        case WEATHER_RAIN:
            if (!anywhere) {
                p->pos[1] = box->center[1] + box->height * rnd_range(0.8f, 1.0f);
            }
            p->vel[0] = windX * rnd_range(0.8f, 1.2f);
            p->vel[1] = -rnd_range(48.0f, 62.0f);
            p->vel[2] = windX * 0.35f;
            p->size = rnd_range(0.5f, 0.9f);
            break;
        case WEATHER_SNOW:
            if (!anywhere) {
                p->pos[1] = box->center[1] + box->height * rnd_range(0.7f, 1.0f);
            }
            p->vel[0] = windX * rnd_range(0.6f, 1.2f);
            p->vel[1] = -rnd_range(5.0f, 10.0f);
            p->vel[2] = windX * rnd_range(0.1f, 0.5f);
            p->size = rnd_range(2.2f, 5.5f);
            break;
        case WEATHER_SAND:
            p->vel[0] = windX * rnd_range(0.7f, 1.3f);
            p->vel[1] = rnd_range(-1.5f, 1.0f);
            p->vel[2] = windX * rnd_range(0.2f, 0.4f);
            p->size = rnd() < 0.06f ? rnd_range(120.0f, 260.0f) : rnd_range(0.8f, 1.8f);
            p->life = rnd_range(20, 70);
            break;
        case WEATHER_EMBERS:
            p->vel[0] = windX * rnd_range(0.5f, 1.5f);
            p->vel[1] = rnd_range(2.0f, 7.0f);
            p->vel[2] = rnd_range(-1.0f, 1.0f);
            p->size = rnd_range(2.0f, 6.0f);
            p->life = rnd_range(40, 140);
            break;
        case WEATHER_SKY:
            p->vel[0] = windX * rnd_range(0.8f, 1.2f);
            p->vel[1] = 0.0f;
            p->vel[2] = windX * 0.25f;
            p->size = rnd_range(0.6f, 1.4f);
            p->life = rnd_range(15, 45);
            break;
    }

    if (kind == WEATHER_RAIN || kind == WEATHER_SNOW) {
        // Where it lands, taking the drift into account
        f32 top = box->center[1] + 1400.0f;
        f32 floorY = landing_height(p->pos[0], top, p->pos[2]);
        f32 t = (p->pos[1] - floorY) / -p->vel[1];
        if (t > 0.0f && t < 200.0f) {
            floorY = landing_height(p->pos[0] + p->vel[0] * t, top, p->pos[2] + p->vel[2] * t);
        }
        p->floorY = floorY;
    }
}

static void add_splash(const struct Particle *drop) {
    struct Particle *s = &sSplashes[sNextSplash];

    sNextSplash = (sNextSplash + 1) % MAX_SPLASHES;
    vec3f_copy(s->pos, (f32 *) drop->pos);
    s->pos[1] = drop->floorY + 2.0f;
    s->age = 1;
}

static void update_particles(struct Particle *particles, s32 count, s32 kind, const struct Box *box, f32 wind) {
    for (s32 i = 0; i < count; i++) {
        struct Particle *p = &particles[i];
        f32 swirl = 0.0f;

        if (kind == WEATHER_SNOW) {
            swirl = 2.0f;
        } else if (kind == WEATHER_EMBERS) {
            swirl = 2.5f;
        }
        p->age++;
        p->pos[0] += p->vel[0] + swirl * sinf(p->phase + p->age * 0.11f);
        p->pos[1] += p->vel[1];
        p->pos[2] += p->vel[2] + swirl * cosf(p->phase + p->age * 0.13f);

        if (p->pos[1] <= p->floorY) {
            if (kind == WEATHER_RAIN && p->pos[1] - p->vel[1] > p->floorY && i % 2 == 0) {
                add_splash(p);
            }
            spawn_particle(p, kind, box, wind, FALSE);
        } else if (p->age >= p->life || p->pos[1] < box->center[1] - box->height * 1.3f
                   || fabsf(p->pos[0] - box->center[0]) > box->radius * 1.15f
                   || fabsf(p->pos[2] - box->center[2]) > box->radius * 1.15f) {
            spawn_particle(p, kind, box, wind, TRUE);
        }
    }
}

static void update_leaves(s32 count, const struct Box *box, f32 wind) {
    for (s32 i = 0; i < count; i++) {
        struct Particle *p = &sLeaves[i];

        p->age++;
        p->pos[0] += p->vel[0] + 3.0f * sinf(p->phase + p->age * 0.07f);
        p->pos[1] += p->vel[1] + 2.5f * sinf(p->phase * 2.0f + p->age * 0.09f);
        p->pos[2] += p->vel[2] + 3.0f * cosf(p->phase + p->age * 0.05f);
        if (p->life == 0 || p->age >= p->life || p->pos[1] < p->floorY) {
            spawn_particle(p, WEATHER_NONE, box, wind, TRUE);
            p->vel[0] = wind * rnd_range(1.0f, 1.8f);
            p->vel[1] = rnd_range(-3.0f, -0.5f);
            p->vel[2] = wind * rnd_range(0.2f, 0.7f);
            p->size = rnd_range(5.0f, 9.0f);
            p->life = rnd_range(90, 240);
            p->floorY = landing_height(p->pos[0], p->pos[1] + 200.0f, p->pos[2]);
            if (p->floorY > p->pos[1]) {
                p->life = 1; // Inside something
                p->pos[1] = -20000.0f;
            }
        }
    }
}

/* Drawing */

// A soft round dot, for snow, embers and dust
ALIGNED8 static u8 sDotTexture[32 * 32 * 2];

static void make_dot_texture(void) {
    for (s32 y = 0; y < 32; y++) {
        for (s32 x = 0; x < 32; x++) {
            f32 dx = (x - 15.5f) / 15.5f, dy = (y - 15.5f) / 15.5f;
            f32 a = clamp01(1.0f - sqrtf(dx * dx + dy * dy));
            sDotTexture[2 * (32 * y + x)] = 255;
            sDotTexture[2 * (32 * y + x) + 1] = 255.0f * a * a * (3.0f - 2.0f * a);
        }
    }
}

#define MAX_QUADS (MAX_DROPS + MAX_LEAVES + MAX_SPLASHES)
static Gfx sGfxBuffer[MAX_QUADS + MAX_QUADS / 8 + 64];
static Vtx sVtxBuffer[4 * MAX_QUADS];
static Mtx sMatrix;

struct Batch {
    Gfx *gfx;
    Vtx *vtx;
    s32 numQuads;
    Vec3f origin;
};

static void batch_flush(struct Batch *b) {
    s32 pending = b->numQuads % 8;

    if (pending != 0) {
        gSPVertex(b->gfx++, VIRTUAL_TO_PHYSICAL(b->vtx - 4 * pending), 4 * pending, 0);
        for (s32 i = 0; i < pending; i++) {
            gSP2Triangles(b->gfx++, 4 * i, 4 * i + 1, 4 * i + 2, 0, 4 * i, 4 * i + 2, 4 * i + 3, 0);
        }
        b->numQuads = 0;
    }
}

// A quad from center - a to center + a, and b to the sides
static void batch_quad(struct Batch *b, Vec3f center, Vec3f a, Vec3f side, const u8 color[3], u8 alpha0, u8 alpha1) {
    static const s8 signs[4][2] = { { -1, -1 }, { -1, 1 }, { 1, 1 }, { 1, -1 } };

    for (s32 i = 0; i < 4; i++) {
        Vtx *v = b->vtx++;
        for (s32 j = 0; j < 3; j++) {
            v->v.ob[j] = (center[j] - b->origin[j] + signs[i][0] * a[j] + signs[i][1] * side[j]) * COORD_SCALE;
        }
        v->v.flag = 0;
        v->v.tc[0] = signs[i][0] < 0 ? 0 : 32 << 5;
        v->v.tc[1] = signs[i][1] < 0 ? 0 : 32 << 5;
        v->v.cn[0] = color[0];
        v->v.cn[1] = color[1];
        v->v.cn[2] = color[2];
        v->v.cn[3] = signs[i][0] < 0 ? alpha0 : alpha1;
    }
    if (++b->numQuads % 8 == 0) {
        gSPVertex(b->gfx++, VIRTUAL_TO_PHYSICAL(b->vtx - 32), 32, 0);
        for (s32 i = 0; i < 8; i++) {
            gSP2Triangles(b->gfx++, 4 * i, 4 * i + 1, 4 * i + 2, 0, 4 * i, 4 * i + 2, 4 * i + 3, 0);
        }
    }
}

static void scaled(Vec3f dest, Vec3f src, f32 s) {
    dest[0] = src[0] * s;
    dest[1] = src[1] * s;
    dest[2] = src[2] * s;
}

// A streak along the direction of movement, facing the camera
static void draw_streak(struct Batch *b, struct Particle *p, f32 length, f32 width, const u8 color[3], u8 alpha) {
    Vec3f along, toCam, side;

    vec3f_copy(along, p->vel);
    vec3f_normalize(along);
    vec3f_dif(toCam, b->origin, p->pos);
    vec3f_cross(side, along, toCam);
    if (side[0] * side[0] + side[1] * side[1] + side[2] * side[2] < 1.0f) {
        return;
    }
    vec3f_normalize(side);
    scaled(along, along, length * 0.5f);
    scaled(side, side, width * 0.5f);
    batch_quad(b, p->pos, along, side, color, alpha / 5, alpha);
}

// Stronger when the weather is worse, and with gusts
static f32 current_wind(const struct LevelWeather *w) {
    return w->wind * (0.55f + 0.6f * sIntensity) * (0.8f + 0.4f * slow_noise(sTime / 100.0f, 77));
}

void weather_at(Vec3f pos, struct WeatherHere *here) {
    const struct LevelWeather *w = current_weather();

    memset(here, 0, sizeof(*here));
    if (w == NULL || configWeather == WEATHER_OFF || sOutside == 0.0f) {
        return;
    }
    if (configWind) {
        here->wind[0] = current_wind(w) * sOutside;
        here->wind[2] = here->wind[0] * 0.35f;
    }
    if (w->kind == WEATHER_RAIN || w->kind == WEATHER_SNOW) {
        struct Surface *ceil = NULL;
        f32 ceil_y = find_ceil(pos[0], pos[1] + 50.0f, pos[2], &ceil);
        bool under_ceil = ceil != NULL && ceil_y > pos[1] + 10.0f && ceil_y < 19000.0f;
        if (!under_ceil && landing_height(pos[0], MAX(pos[1] + 4500.0f, 12000.0f), pos[2]) < pos[1] + 100.0f) {
            f32 amount = clamp01(sIntensity) * sOutside;
            here->rain = w->kind == WEATHER_RAIN ? amount : 0.0f;
            here->snow = w->kind == WEATHER_SNOW ? amount : 0.0f;
        }
    }
}

// Many more particles, which don't need the lists below
static void draw_with_gpu(const struct LevelWeather *w, Vec3f camPos, Vec3f camFocus) {
    static const u8 kinds[] = {
        [WEATHER_NONE] = SCENE_WEATHER_NONE, [WEATHER_RAIN] = SCENE_WEATHER_RAIN, [WEATHER_SNOW] = SCENE_WEATHER_SNOW,
        [WEATHER_SAND] = SCENE_WEATHER_SAND, [WEATHER_EMBERS] = SCENE_WEATHER_EMBERS, [WEATHER_SKY] = SCENE_WEATHER_SKY,
        [WEATHER_CAVE] = SCENE_WEATHER_CAVE,
    };
    struct SceneParticles *air = &gSceneEffects.particles;
    s32 on = w != NULL && configWeather != WEATHER_OFF && sOutside > 0.0f, kind = on ? w->kind : WEATHER_NONE;
    f32 wind = on ? current_wind(w) : 0.0f, leaves = on && configWind ? w->leaves / 14.0f * (1.0f - 0.6f * gSceneEffects.wetness) : 0.0f;
    Vec3f forward;

    if (!configWind && (kind == WEATHER_SAND || kind == WEATHER_SKY)) {
        kind = WEATHER_NONE; // These are nothing but wind
    }
    vec3f_dif(forward, camFocus, camPos);
    if (forward[0] == 0.0f && forward[1] == 0.0f && forward[2] == 0.0f) {
        return;
    }
    vec3f_normalize(forward);
    for (s32 i = 0; i < 3; i++) {
        // As bright as the haze of the level: it is night in the haunted house
        f32 bright = on && kind != WEATHER_EMBERS && kind != WEATHER_NONE ? w->haze[1] / 205.0f : 1.0f;
        air->light[i] = MIN(0.22f + 0.78f * bright, 1.0f) * (1.0f - 0.14f * gSceneEffects.wetness);
        air->light[i] *= 0.35f + 0.65f * MIN(gSceneEffects.day.light[i], 1.0f);
        air->tint[i] = kind == WEATHER_SAND ? (const f32[]) { 0.93f, 0.76f, 0.50f }[i]
                       : kind == WEATHER_CAVE ? (gCurrLevelNum == LEVEL_SSL ? (const f32[]) { 0.96f, 0.84f, 0.58f }[i]
                                                                            : (const f32[]) { 0.66f, 0.90f, 0.96f }[i])
                       : kind == WEATHER_EMBERS ? (const f32[]) { 0.98f, 0.52f, 0.24f }[i]
                       : 0.97f;
    }
    air->wind[0] = configWind ? wind : 0.0f;
    air->wind[1] = 0.0f;
    air->wind[2] = configWind ? wind * 0.35f : 0.0f;
    air->halfway = TRUE; // Until mtx_patch_interpolated
    particles_update(kinds[kind], on ? sIntensity * sOutside * w->amount / 100.0f : 0.0f, wind, leaves, camPos, forward);
}

Gfx *weather_render(Vec3f camPos, Vec3f camFocus) {
    const struct LevelWeather *w = current_weather();
    s32 kind = w != NULL ? w->kind : WEATHER_NONE;
    static const u8 maxima[] = { 0, 150, 130, 80, 40, 9, 0 }; // Tens of particles per kind
    s32 paused = gMenuMode != MENU_MODE_NONE;
    s32 count, numLeaves, i;
    struct Box box;
    struct Batch batch;
    Vec3f forward, right, up;
    Mat4 local;
    f32 target, wind;

    if (!paused) {
        sTime++;
        if (gMarioObject != NULL && sSunnyStartFrames > 0) {
            sSunnyStartFrames--;
        }
    }
    s32 arrives = sActiveLevel != gCurrLevelNum || sActiveArea != gCurrAreaIndex;
    if (arrives) {
        // Arrive with the weather already there
        sActiveLevel = gCurrLevelNum;
        sActiveArea = gCurrAreaIndex;
        sActiveKind = WEATHER_NONE;
        sIntensity = target_intensity(w);
        memset(sSplashes, 0, sizeof(sSplashes));
        memset(sLeaves, 0, sizeof(sLeaves));
        sLightningCooldown = 180 + (s32) (rnd() * 240.0f);
        sFlashTimer = 0;
        sThunderDelay = 0;
    }
    target = target_intensity(w);
    sIntensity += target > sIntensity ? 0.006f : -0.006f;
    if (fabsf(target - sIntensity) < 0.007f) {
        sIntensity = target;
    }
    update_puddles(w, arrives, paused);

    // Lightning flashes and delayed thunder during heavy rain storms
    bool cameraUnderwater = camPos[1] < find_water_level(camPos[0], camPos[2]);
    sUnderwaterTarget = configAmbientAudio && (cameraUnderwater || gSceneEffects.underwater) ? 1.0f : 0.0f;
    // Subtle indoor hall & cave reverb target (0 outdoors or underwater)
    if (configAmbientAudio && !cameraUnderwater && !gSceneEffects.underwater) {
        f32 rev = 0.0f;
        if (gCurrLevelNum == LEVEL_CASTLE) {
            rev = 0.22f;
        } else if (gCurrLevelNum == LEVEL_HMC || gCurrLevelNum == LEVEL_COTMC || gCurrLevelNum == LEVEL_VCUTM
                   || gCurrLevelNum == LEVEL_PSS || gCurrLevelNum == LEVEL_SA
                   || gCurrLevelNum == LEVEL_BOWSER_1 || gCurrLevelNum == LEVEL_BOWSER_2 || gCurrLevelNum == LEVEL_BOWSER_3
                   || gCurrLevelNum == LEVEL_BITDW || gCurrLevelNum == LEVEL_BITFS) {
            rev = 0.28f;
        } else if (gCurrLevelNum == LEVEL_BBH && sOutside < 0.25f) {
            rev = 0.24f;
        } else if (gCurrLevelNum == LEVEL_SSL && gCurrAreaIndex == 2) {
            rev = 0.26f;
        }
        sReverbTarget = rev;
    } else {
        sReverbTarget = 0.0f;
    }
    bool heavyStorm = configAmbientAudio && configRain && configWeather != WEATHER_OFF
                      && w != NULL && kind == WEATHER_RAIN && sOutside > 0.25f && sIntensity > 0.62f;
    if (!paused) {
        if (sFlashTimer > 0) {
            sFlashTimer--;
        }
        if (sThunderDelay > 0) {
            if (--sThunderDelay == 0 && configAmbientAudio) {
                sThunderTrigger = sThunderStrength;
                controls_rumble(0.45f * sThunderStrength, 0.12f * sThunderStrength, 420);
            }
        }
        if (heavyStorm) {
            if (sLightningCooldown > 0) {
                sLightningCooldown--;
            } else {
                sFlashTimer = 11;
                sThunderDelay = 24 + (s32) (rnd() * 48.0f);
                sThunderStrength = 0.55f + 0.45f * (1.0f - (f32) (sThunderDelay - 24) / 48.0f);
                sLightningCooldown = 240 + (s32) (rnd() * 420.0f);
            }
        } else {
            sLightningCooldown = 180 + (s32) (rnd() * 240.0f);
        }
    }
    if (sFlashTimer > 0 && !cameraUnderwater) {
        // Realistic double-peak bolt flash profile
        static const f32 flashCurve[12] = { 0.0f, 0.08f, 0.16f, 0.28f, 0.44f, 0.72f, 0.92f, 0.65f, 0.24f, 0.85f, 1.00f, 0.55f };
        f32 flash = flashCurve[sFlashTimer < 12 ? sFlashTimer : 11] * sOutside;
        static const f32 boltTint[3] = { 0.88f, 0.94f, 1.15f };
        for (s32 c = 0; c < 3; c++) {
            gSceneEffects.day.light[c] = MIN(gSceneEffects.day.light[c] + flash * 0.78f * boltTint[c], 2.2f);
            gSceneEffects.day.cloud[c] = MIN(gSceneEffects.day.cloud[c] + flash * 0.85f * boltTint[c], 1.8f);
            gSceneEffects.day.under[c] = MIN(gSceneEffects.day.under[c] + flash * 0.70f * boltTint[c], 1.6f);
            gSceneEffects.haze_color[c] = MIN(gSceneEffects.haze_color[c] + flash * 0.52f * boltTint[c], 1.0f);
        }
    }

    if (gCanDrawParticles) {
        draw_with_gpu(w, camPos, camFocus);
    }
    if (w == NULL || configWeather == WEATHER_OFF || cameraUnderwater) {
        sWindVolume = sBirdsVolume = sCricketsVolume = sEmbersVolume = 0.0f;
        sOceanVolume = sGlacialVolume = sSpookyVolume = sCaveDripVolume = 0.0f;
        // Inside Peach's Castle: gently convey muffled rain & distant thunder whenever a storm is active outside!
        if (gCurrLevelNum == LEVEL_CASTLE && !cameraUnderwater && configAmbientAudio && configRain && configWeather != WEATHER_OFF) {
            f32 outRain = 0.0f;
            if (configWeather == WEATHER_AUTO) {
                if (sSunnyStartFrames <= 0) {
                    f32 str = slow_noise(sTime / (30.0f * 45.0f), LEVEL_CASTLE_GROUNDS);
                    outRain = clamp01((str - 0.45f) / 0.4f);
                }
            } else {
                static const f32 fixedOut[] = { 0.0f, 0.0f, 0.4f, 0.75f, 1.0f };
                outRain = fixedOut[configWeather <= 4 ? configWeather : 3];
            }
            sRainVolume = outRain * 0.26f;
            sShelterTarget = 1.0f;
            if (!paused && outRain > 0.62f) {
                if (sLightningCooldown > 0) {
                    sLightningCooldown--;
                } else {
                    sThunderTrigger = 0.32f + 0.20f * outRain;
                    sLightningCooldown = 360 + (s32) (rnd() * 480.0f);
                }
            }
        } else {
            sRainVolume = 0.0f;
            sShelterTarget = 0.0f;
        }
        return NULL;
    }
    wind = current_wind(w);
    {
        // Quieter and acoustically muffled under a roof, porch, archway or inside the castle
        struct Surface *cam_ceil = NULL;
        f32 cam_ceil_y = find_ceil(camPos[0], camPos[1] + 30.0f, camPos[2], &cam_ceil);
        bool under_roof = (cam_ceil != NULL && cam_ceil_y > camPos[1] && cam_ceil_y < 19000.0f)
                          || landing_height(camPos[0], MAX(camPos[1] + 4500.0f, 12000.0f), camPos[2]) > camPos[1];
        bool sheltered = under_roof || sOutside == 0.0f;
        sShelterTarget = sheltered ? 1.0f : 0.0f;
        f32 open = sheltered ? 0.32f : 1.0f;
        // Wind swells naturally as Mario climbs high mountain peaks (BoB, WF, CCM, TTM, TTC, RR)
        f32 altitudeBoost = 1.0f;
        if (!sheltered && (gCurrLevelNum == LEVEL_BOB || gCurrLevelNum == LEVEL_WF || gCurrLevelNum == LEVEL_CCM
                           || gCurrLevelNum == LEVEL_TTM || gCurrLevelNum == LEVEL_TTC || gCurrLevelNum == LEVEL_RR)) {
            altitudeBoost = 1.0f + 0.85f * clamp01((camPos[1] - 1200.0f) / 3200.0f);
        }
        sRainVolume = kind == WEATHER_RAIN ? sIntensity * w->amount / 100.0f * open : 0.0f;
        sWindVolume = configWind ? clamp01(wind / 40.0f * altitudeBoost) * open : 0.0f;
        if (configAmbientAudio && sOutside > 0.3f) {
            bool grassyOutdoor = gCurrLevelNum == LEVEL_CASTLE_GROUNDS || gCurrLevelNum == LEVEL_BOB
                                 || gCurrLevelNum == LEVEL_WF || gCurrLevelNum == LEVEL_THI || gCurrLevelNum == LEVEL_TTM;
            f32 dry = clamp01(1.0f - sRainVolume * 4.0f);
            sBirdsVolume = grassyOutdoor && gSceneEffects.day.night < 0.35f
                           ? dry * (1.0f - gSceneEffects.day.night / 0.35f) * open : 0.0f;
            f32 nightAmt = (gCurrLevelNum == LEVEL_BBH || gCurrLevelNum == LEVEL_CASTLE_COURTYARD) ? 0.85f : clamp01((gSceneEffects.day.night - 0.40f) / 0.35f);
            sCricketsVolume = (gSceneEffects.day.active || gCurrLevelNum == LEVEL_BBH || gCurrLevelNum == LEVEL_CASTLE_COURTYARD)
                              ? nightAmt * clamp01(1.0f - sRainVolume * 2.0f) * open : 0.0f;
            sEmbersVolume = kind == WEATHER_EMBERS ? (0.45f + 0.55f * sIntensity) : 0.0f;
            sOceanVolume = (gCurrLevelNum == LEVEL_JRB || gCurrLevelNum == LEVEL_DDD) ? open : 0.0f;
            sGlacialVolume = (gCurrLevelNum == LEVEL_CCM || gCurrLevelNum == LEVEL_SL) ? (0.55f + 0.45f * sIntensity) * open : 0.0f;
            sSpookyVolume = gCurrLevelNum == LEVEL_BBH ? 1.0f : 0.0f;
            sCaveDripVolume = (gCurrLevelNum == LEVEL_HMC || gCurrLevelNum == LEVEL_COTMC) ? 0.75f : 0.0f;
        } else {
            sBirdsVolume = sCricketsVolume = sEmbersVolume = 0.0f;
            sOceanVolume = sGlacialVolume = sCaveDripVolume = 0.0f;
            sSpookyVolume = (configAmbientAudio && gCurrLevelNum == LEVEL_BBH) ? 0.85f : 0.0f;
        }
    }
    if (gCanDrawParticles || sOutside == 0.0f) {
        return NULL;
    }

    vec3f_dif(forward, camFocus, camPos);
    if (forward[0] == 0.0f && forward[1] == 0.0f && forward[2] == 0.0f) {
        return NULL;
    }
    vec3f_normalize(forward);
    right[0] = -forward[2];
    right[1] = 0.0f;
    right[2] = forward[0];
    vec3f_normalize(right);
    vec3f_cross(up, right, forward);

    box.radius = kind == WEATHER_RAIN ? 1000.0f : 1200.0f;
    box.height = 750.0f;
    for (i = 0; i < 3; i++) {
        box.center[i] = camPos[i] + forward[i] * box.radius * 0.75f;
    }

    if (!configWind && (kind == WEATHER_SAND || kind == WEATHER_SKY)) {
        kind = WEATHER_NONE; // These are nothing but wind
    }
    count = maxima[kind] * 10 * sIntensity * w->amount / 100.0f;
    numLeaves = configWind ? w->leaves * 1.6f * (1.0f - 0.6f * gSceneEffects.wetness) : 0;
    if (numLeaves > MAX_LEAVES) {
        numLeaves = MAX_LEAVES;
    }

    if (sActiveKind != kind) {
        sActiveKind = kind;
        for (i = 0; i < MAX_DROPS && kind != WEATHER_NONE; i++) {
            spawn_particle(&sParticles[i], kind, &box, wind, TRUE);
        }
    }
    if (!paused) {
        update_particles(sParticles, count, kind, &box, wind);
        update_leaves(numLeaves, &box, wind);
    }

    // Everything as one display list, in buffers of its own: the game's are not big enough. It is drawn
    // before the next frame starts, so one of each will do.
    batch.gfx = sGfxBuffer;
    batch.vtx = sVtxBuffer;
    batch.numQuads = 0;
    vec3f_copy(batch.origin, camPos);

    mtxf_identity(local);
    local[0][0] = local[1][1] = local[2][2] = 1.0f / COORD_SCALE;
    vec3f_copy(local[3], camPos);
    mtxf_to_mtx(&sMatrix, local);

    // On top of the camera of the list, which is a different one in each of the two frames of an update
    gSPMatrix(batch.gfx++, VIRTUAL_TO_PHYSICAL(&sMatrix), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_NOPUSH);
    gDPPipeSync(batch.gfx++);
    gDPSetCycleType(batch.gfx++, G_CYC_1CYCLE);
    gSPClearGeometryMode(batch.gfx++, G_LIGHTING | G_CULL_BOTH | G_FOG);
    gSPSetGeometryMode(batch.gfx++, G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH);
    gDPSetRenderMode(batch.gfx++, G_RM_ZB_XLU_SURF, G_RM_ZB_XLU_SURF2);

    // Plain colored: streaks and leaves
    gSPTexture(batch.gfx++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_OFF);
    gDPSetCombineMode(batch.gfx++, G_CC_SHADE, G_CC_SHADE);
    for (i = 0; i < count; i++) {
        struct Particle *p = &sParticles[i];
        Vec3f d;
        f32 dist;

        vec3f_dif(d, p->pos, camPos);
        dist = d[0] * forward[0] + d[1] * forward[1] + d[2] * forward[2];
        if (dist < 40.0f || p->pos[1] < p->floorY) {
            continue;
        }
        if (kind == WEATHER_RAIN) {
            static const u8 color[] = { 196, 208, 222 };
            draw_streak(&batch, p, 52.0f, p->size + dist * 0.0009f, color, 130.0f * clamp01(dist / 300.0f));
        } else if (kind == WEATHER_SAND && p->size < 10.0f) {
            static const u8 color[] = { 236, 204, 148 };
            draw_streak(&batch, p, 30.0f, p->size + dist * 0.0012f, color, 170.0f * clamp01(dist / 200.0f));
        } else if (kind == WEATHER_SKY) {
            static const u8 color[] = { 255, 255, 255 };
            f32 fade = sinf(3.14159f * p->age / p->life);
            draw_streak(&batch, p, 260.0f, p->size + dist * 0.001f, color, 90.0f * clamp01(fade));
        }
    }
    for (i = 0; i < numLeaves; i++) {
        static const u8 colors[][3] = { { 92, 128, 44 }, { 132, 140, 52 }, { 150, 104, 40 }, { 74, 104, 40 } };
        struct Particle *p = &sLeaves[i];
        f32 t = p->phase + p->age * 0.19f, s = p->size;
        Vec3f a = { s * cosf(t), s * sinf(t) * 0.8f, s * sinf(t * 0.7f) * 0.6f };
        Vec3f b = { -s * 0.5f * sinf(t), s * 0.5f * cosf(t) * sinf(t * 0.6f), s * 0.5f * cosf(t * 0.7f) };

        if (p->pos[1] > -19000.0f && fabsf(p->pos[0] - camPos[0]) < 3500.0f && fabsf(p->pos[2] - camPos[2]) < 3500.0f
            && fabsf(p->pos[1] - camPos[1]) < 3500.0f) {
            batch_quad(&batch, p->pos, a, b, colors[i % 4], 255, 255);
        }
    }
    batch_flush(&batch);

    // Soft dots: snow, embers, dust and splashes
    gDPPipeSync(batch.gfx++);
    gSPTexture(batch.gfx++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
    gDPSetCombineMode(batch.gfx++, G_CC_MODULATEIA, G_CC_MODULATEIA);
    if (sDotTexture[0] == 0) {
        make_dot_texture();
    }
    gDPLoadTextureBlock(batch.gfx++, VIRTUAL_TO_PHYSICAL(sDotTexture), G_IM_FMT_IA, G_IM_SIZ_16b, 32, 32, 0,
                        G_TX_CLAMP | G_TX_NOMIRROR, G_TX_CLAMP | G_TX_NOMIRROR, 5, 5, G_TX_NOLOD, G_TX_NOLOD);
    for (i = 0; i < count && (kind == WEATHER_SNOW || kind == WEATHER_EMBERS || kind == WEATHER_SAND); i++) {
        struct Particle *p = &sParticles[i];
        u8 color[3] = { 250, 252, 255 };
        Vec3f d, a, b;
        f32 dist, size = p->size, alpha = 235.0f;

        vec3f_dif(d, p->pos, camPos);
        dist = d[0] * forward[0] + d[1] * forward[1] + d[2] * forward[2];
        if (dist < 40.0f || p->pos[1] < p->floorY) {
            continue;
        }
        if (kind == WEATHER_SAND) {
            if (size < 10.0f) {
                continue;
            }
            color[0] = 226, color[1] = 190, color[2] = 134;
            alpha = 46.0f * sinf(3.14159f * p->age / p->life) * clamp01(dist / 500.0f);
        } else if (kind == WEATHER_EMBERS) {
            f32 fade = 1.0f - (f32) p->age / p->life;
            if (i % 3 == 0) { // Ash
                color[0] = 96, color[1] = 88, color[2] = 84;
                alpha = 150.0f * fade;
            } else {
                f32 flicker = 0.75f + 0.25f * sinf(p->phase + p->age * 0.9f);
                color[0] = 255, color[1] = 90 + 110 * fade * flicker, color[2] = 30 + 50 * fade;
                alpha = 255.0f * clamp01(fade * 2.0f) * flicker;
            }
        }
        size += dist * 0.0012f; // Don't let far ones flicker
        scaled(a, up, size);
        scaled(b, right, size);
        batch_quad(&batch, p->pos, a, b, color, alpha, alpha);
    }
    for (i = 0; i < MAX_SPLASHES; i++) {
        struct Particle *s = &sSplashes[i];
        static const u8 color[] = { 214, 224, 236 };

        if (s->age > 0 && fabsf(s->pos[0] - camPos[0]) < 2500.0f && fabsf(s->pos[2] - camPos[2]) < 2500.0f
            && fabsf(s->pos[1] - camPos[1]) < 2500.0f) {
            f32 r = 3.0f + 3.5f * s->age;
            Vec3f a = { r, 0.0f, 0.0f }, b = { 0.0f, 0.0f, r };
            u8 alpha = 120 - 22 * s->age;
            batch_quad(&batch, s->pos, a, b, color, alpha, alpha);
        }
        if (s->age > 0 && !paused && ++s->age > 5) {
            s->age = 0;
        }
    }
    batch_flush(&batch);

    // Back to what the next display lists expect
    gDPPipeSync(batch.gfx++);
    gSPTexture(batch.gfx++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_OFF);
    gDPSetCombineMode(batch.gfx++, G_CC_SHADE, G_CC_SHADE);
    gDPSetRenderMode(batch.gfx++, G_RM_AA_ZB_XLU_SURF, G_RM_AA_ZB_XLU_SURF2);
    gSPSetGeometryMode(batch.gfx++, G_LIGHTING | G_CULL_BACK);
    gSPEndDisplayList(batch.gfx++);
    return sGfxBuffer;
}

/* Sound */

void weather_footstep_sound(s32 surface, f32 strength) {
    if (!configAmbientAudio || surface <= STEP_SURF_NONE || strength <= 0.05f) {
        return;
    }
    sStepStrengthTrigger = strength > 1.5f ? 1.5f : strength;
    sStepSurfTrigger = surface;
}

void weather_mix_audio(s16 *samples, s32 numFrames) {
    static f32 rainVol, windVol, windPhase, shelterAmt;
    static f32 birdsVol, cricketsVol, embersVol, underwaterAmt, reverbAmt;
    static f32 oceanVol, glacialVol, spookyVol, caveDripVol;
    static f32 oceanPhase, oceanLp[2], glacialPhase, owlPhase, owlPan;
    static s32 owlCooldown = 220000, owlSamplesLeft, owlTotalSamples, owlNotesLeft;
    static f32 dripPhase, dripFreq, dripPan;
    static s32 dripCooldown = 95000, dripSamplesLeft, dripTotalSamples;
    static f32 rainLow[2], rainHigh[2], rainMuffle[2], windLow[2], windLow2[2];
    static f32 thunderLow[2], thunderLow2[2], uwLow[2];
    static f32 thunderEnv, thunderCrack, thunderModPhase;
    static f32 birdPhase, birdPan, birdBaseFreq, birdSweep;
    static s32 birdCooldown = 48000, birdSamplesLeft, birdTotalSamples, birdNotesLeft;
    static f32 cricketPhase, cricketLfoPhase, cricketGatePhase;
    static f32 emberRumble[2], emberPop[2];
    static s32 stepSurf, stepPos, stepLen;
    static f32 stepGain, stepLp, stepHp, stepPhase1, stepPhase2;
    static f32 revBuf[4096][2], revDamp[2];
    static s32 revIdx;
    static u32 seed = 0x9E3779B9;
    // Fade out while paused
    f32 on = gMenuMode != MENU_MODE_NONE ? 0.3f : 1.0f;

    f32 trig = sThunderTrigger;
    if (trig > 0.0f) {
        sThunderTrigger = 0.0f;
        thunderEnv = MAX(thunderEnv, trig);
        thunderCrack = MAX(thunderCrack, trig);
        thunderModPhase = 0.0f;
    }
    s32 st = sStepSurfTrigger;
    if (st != STEP_SURF_NONE) {
        sStepSurfTrigger = STEP_SURF_NONE;
        stepSurf = st;
        stepGain = sStepStrengthTrigger;
        stepPos = 0;
        stepPhase1 = stepPhase2 = 0.0f;
        stepLen = st == STEP_SURF_WATER ? 2400 : st == STEP_SURF_SNOW ? 2100 : st == STEP_SURF_SAND ? 1850
                  : st == STEP_SURF_GRASS ? 1700 : st == STEP_SURF_METAL ? 1600 : 1250;
    }

    for (s32 i = 0; i < numFrames; i++) {
        rainVol += (sRainVolume * on - rainVol) * 0.0002f;
        windVol += (sWindVolume * on - windVol) * 0.0002f;
        shelterAmt += (sShelterTarget - shelterAmt) * 0.0005f;
        birdsVol += (sBirdsVolume * on - birdsVol) * 0.00015f;
        cricketsVol += (sCricketsVolume * on - cricketsVol) * 0.00015f;
        embersVol += (sEmbersVolume * on - embersVol) * 0.0002f;
        underwaterAmt += (sUnderwaterTarget - underwaterAmt) * 0.0012f;
        reverbAmt += (sReverbTarget - reverbAmt) * 0.0006f;
        oceanVol += (sOceanVolume * on - oceanVol) * 0.00018f;
        glacialVol += (sGlacialVolume * on - glacialVol) * 0.00018f;
        spookyVol += (sSpookyVolume * on - spookyVol) * 0.00018f;
        caveDripVol += (sCaveDripVolume * on - caveDripVol) * 0.00020f;

        if (rainVol < 0.0005f && windVol < 0.0005f && thunderEnv < 0.0005f
            && birdsVol < 0.0005f && cricketsVol < 0.0005f && embersVol < 0.0005f
            && oceanVol < 0.0005f && glacialVol < 0.0005f && spookyVol < 0.0005f
            && caveDripVol < 0.0005f && underwaterAmt < 0.0005f && reverbAmt < 0.0005f && stepPos >= stepLen) {
            continue;
        }

        // Surface-matched subtle footstep foley burst (snow crunch, puddle splash, grass rustle, wood knock, metal clink)
        f32 stepSample = 0.0f;
        if (stepPos < stepLen) {
            seed = seed * 1664525 + 1013904223;
            f32 sn = (s32) seed / 2147483648.0f;
            f32 u = (f32) stepPos / (f32) stepLen;
            f32 env = (u < 0.12f ? (u / 0.12f) : (1.0f - u) * (1.0f - u)) * stepGain;
            if (stepSurf == STEP_SURF_SNOW) {
                // Crisp crunchy snow-pack crackle
                stepLp += (sn - stepLp) * 0.55f;
                stepHp += (stepLp - stepHp) * 0.18f;
                f32 crunch = 0.55f + 0.45f * sinf(u * 42.0f);
                stepSample = (stepLp - stepHp) * env * crunch * 2200.0f;
            } else if (stepSurf == STEP_SURF_SAND) {
                stepLp += (sn - stepLp) * 0.65f;
                stepHp += (stepLp - stepHp) * 0.25f;
                stepSample = (stepLp - stepHp) * env * 1850.0f;
            } else if (stepSurf == STEP_SURF_GRASS) {
                stepLp += (sn - stepLp) * 0.48f;
                stepHp += (stepLp - stepHp) * 0.22f;
                stepSample = (stepLp - stepHp) * env * 1350.0f;
            } else if (stepSurf == STEP_SURF_WATER) {
                f32 cutoff = 0.35f - 0.22f * u;
                stepLp += (sn - stepLp) * cutoff;
                stepHp += (stepLp - stepHp) * 0.08f;
                stepSample = (stepLp - stepHp) * env * 2800.0f;
            } else if (stepSurf == STEP_SURF_WOOD) {
                stepPhase1 += (220.0f - 55.0f * u) * (6.2831853f / 32000.0f);
                stepSample = (sinf(stepPhase1) * 0.72f + sn * 0.25f) * env * (1.0f - u) * 1650.0f;
            } else if (stepSurf == STEP_SURF_METAL) {
                stepPhase1 += 1160.0f * (6.2831853f / 32000.0f);
                stepPhase2 += 1930.0f * (6.2831853f / 32000.0f);
                stepSample = (sinf(stepPhase1) * 0.55f + sinf(stepPhase2) * 0.35f + sn * 0.2f) * env * (1.0f - u) * 1550.0f;
            } else {
                stepLp += (sn - stepLp) * 0.42f;
                stepHp += (stepLp - stepHp) * 0.14f;
                stepSample = (stepLp - stepHp) * env * (1.0f - u) * 1050.0f;
            }
            stepPos++;
        }

        windPhase += 0.00003f;
        if (windPhase > 628.3185f) {
            windPhase -= 628.3185f;
        }
        f32 gust = 0.6f + 0.25f * sinf(windPhase) + 0.15f * sinf(windPhase * 2.7f);

        // Rolling thunder envelope (~3.2s tail with distant echo swells)
        f32 thunderGain = 0.0f;
        if (thunderEnv > 0.0005f) {
            thunderEnv *= 0.999962f;
            thunderCrack *= 0.99945f;
            thunderModPhase += 0.00055f;
            f32 roll = 0.65f + 0.25f * sinf(thunderModPhase) + 0.18f * sinf(thunderModPhase * 2.3f + 0.8f);
            thunderGain = thunderEnv * roll;
        } else {
            thunderEnv = thunderCrack = 0.0f;
        }

        // Gentle daytime birdsong chirps (2-3 soft melodic notes every few seconds)
        f32 birdSampleL = 0.0f, birdSampleR = 0.0f;
        if (birdsVol > 0.002f) {
            if (birdSamplesLeft > 0) {
                f32 t = 1.0f - (f32) birdSamplesLeft / (f32) birdTotalSamples;
                f32 env = sinf(t * 3.14159265f);
                f32 freq = birdBaseFreq + birdSweep * sinf(t * 3.14159265f * 1.4f);
                birdPhase += freq * (6.2831853f / 32000.0f);
                if (birdPhase > 628.3185f) birdPhase -= 628.3185f;
                f32 s = sinf(birdPhase) * env * env * birdsVol * 620.0f;
                birdSampleL = s * (1.0f - birdPan);
                birdSampleR = s * birdPan;
                if (--birdSamplesLeft == 0) {
                    if (birdNotesLeft > 0) {
                        birdNotesLeft--;
                        birdCooldown = 2600 + (s32) ((seed >> 16) % 2400);
                    } else {
                        birdCooldown = 75000 + (s32) ((seed >> 12) % 130000);
                    }
                }
            } else if (--birdCooldown <= 0) {
                seed = seed * 1664525 + 1013904223;
                if (birdNotesLeft == 0) {
                    birdNotesLeft = 1 + (s32) ((seed >> 24) & 1);
                    birdPan = 0.25f + 0.5f * ((seed & 0xFFFF) / 65535.0f);
                }
                birdBaseFreq = 2500.0f + ((seed >> 8) & 0x3FF) * 1.4f;
                birdSweep = ((seed >> 20) & 1) ? 850.0f : -650.0f;
                birdTotalSamples = 2600 + (s32) ((seed >> 14) % 2200);
                birdSamplesLeft = birdTotalSamples;
                birdPhase = 0.0f;
            }
        }

        // Soft night crickets (rhythmic pulsing trills with quiet pauses)
        f32 cricketSample = 0.0f;
        if (cricketsVol > 0.002f) {
            cricketPhase += 4180.0f * (6.2831853f / 32000.0f);
            cricketLfoPhase += 27.0f * (6.2831853f / 32000.0f);
            cricketGatePhase += 0.42f * (6.2831853f / 32000.0f);
            if (cricketPhase > 628.3185f) cricketPhase -= 628.3185f;
            if (cricketLfoPhase > 628.3185f) cricketLfoPhase -= 628.3185f;
            if (cricketGatePhase > 628.3185f) cricketGatePhase -= 628.3185f;
            f32 gate = sinf(cricketGatePhase);
            if (gate > 0.15f) {
                f32 pulse = 0.5f + 0.5f * sinf(cricketLfoPhase);
                cricketSample = sinf(cricketPhase) * pulse * pulse * (gate - 0.15f) * cricketsVol * 420.0f;
            }
        }

        // Biome soundscapes: ocean surf swell (JRB/DDD), icy whistle (CCM/SL), distant haunted owl (BBH)
        f32 oceanSwell = 0.0f;
        if (oceanVol > 0.002f) {
            oceanPhase += 0.13f * (6.2831853f / 32000.0f);
            if (oceanPhase > 628.3185f) oceanPhase -= 628.3185f;
            f32 w = 0.5f + 0.5f * sinf(oceanPhase) * (0.72f + 0.28f * sinf(oceanPhase * 0.37f));
            oceanSwell = w * w * oceanVol;
        }
        f32 glacialWhistle = 0.0f;
        if (glacialVol > 0.002f) {
            f32 wf = 540.0f + 160.0f * sinf(windPhase * 1.4f);
            glacialPhase += wf * (6.2831853f / 32000.0f);
            if (glacialPhase > 628.3185f) glacialPhase -= 628.3185f;
            glacialWhistle = sinf(glacialPhase) * (0.35f + 0.65f * gust * gust) * glacialVol * 190.0f;
        }
        f32 owlL = 0.0f, owlR = 0.0f;
        if (spookyVol > 0.002f) {
            if (owlSamplesLeft > 0) {
                f32 t = 1.0f - (f32) owlSamplesLeft / (f32) owlTotalSamples;
                f32 env = sinf(t * 3.14159265f);
                f32 freq = (owlNotesLeft == 1 ? 430.0f : 385.0f) - 42.0f * t;
                owlPhase += freq * (6.2831853f / 32000.0f);
                if (owlPhase > 628.3185f) owlPhase -= 628.3185f;
                f32 os = (sinf(owlPhase) * 0.85f + sinf(owlPhase * 2.0f) * 0.15f) * env * env * spookyVol * 460.0f;
                owlL = os * (1.0f - owlPan);
                owlR = os * owlPan;
                if (--owlSamplesLeft == 0) {
                    if (owlNotesLeft > 0) {
                        owlNotesLeft--;
                        owlCooldown = 7500;
                    } else {
                        owlCooldown = 360000 + (s32) ((seed >> 10) % 340000);
                    }
                }
            } else if (--owlCooldown <= 0) {
                seed = seed * 1664525 + 1013904223;
                if (owlNotesLeft == 0) {
                    owlNotesLeft = 1;
                    owlPan = 0.2f + 0.6f * ((seed & 0xFFFF) / 65535.0f);
                }
                owlTotalSamples = owlNotesLeft == 1 ? 11500 : 18500;
                owlSamplesLeft = owlTotalSamples;
                owlPhase = 0.0f;
            }
        }

        // Resonant subterranean water droplet plink echoing softly in HMC & COTMC caverns
        f32 dripL = 0.0f, dripR = 0.0f;
        if (caveDripVol > 0.002f) {
            if (dripSamplesLeft > 0) {
                f32 t = 1.0f - (f32) dripSamplesLeft / (f32) dripTotalSamples;
                f32 env = (t < 0.08f ? t / 0.08f : (1.0f - t) * (1.0f - t));
                f32 freq = dripFreq * (1.0f + 0.58f * t * t);
                dripPhase += freq * (6.2831853f / 32000.0f);
                if (dripPhase > 628.3185f) dripPhase -= 628.3185f;
                f32 ds = sinf(dripPhase) * env * caveDripVol * 580.0f;
                dripL = ds * (1.0f - dripPan);
                dripR = ds * dripPan;
                if (--dripSamplesLeft == 0) {
                    dripCooldown = 95000 + (s32) ((seed >> 11) % 145000);
                }
            } else if (--dripCooldown <= 0) {
                seed = seed * 1664525 + 1013904223;
                dripFreq = 680.0f + ((seed >> 8) & 0x1FF) * 1.15f;
                dripPan = 0.20f + 0.60f * ((seed & 0xFFFF) / 65535.0f);
                dripTotalSamples = 1150 + (s32) ((seed >> 18) % 650);
                dripSamplesLeft = dripTotalSamples;
                dripPhase = 0.0f;
            }
        }

        for (s32 c = 0; c < 2; c++) {
            seed = seed * 1664525 + 1013904223;
            f32 noise = (s32) seed / 2147483648.0f;
            f32 add = 0.0f;

            if (rainVol > 0.0005f || windVol > 0.0005f) {
                // Rain: band-pass noise, softly low-pass muffled when sheltered under roofs or inside porches
                rainLow[c] += (noise - rainLow[c]) * 0.45f;
                rainHigh[c] += (rainLow[c] - rainHigh[c]) * 0.06f;
                f32 rainSig = rainLow[c] - rainHigh[c];
                rainMuffle[c] += (rainSig - rainMuffle[c]) * 0.14f;
                rainSig = rainSig + (rainMuffle[c] - rainSig) * (shelterAmt * 0.85f);
                // Wind: only the lowest ones, moving with the gusts
                windLow[c] += (noise - windLow[c]) * (0.012f + 0.03f * gust);
                windLow2[c] += (windLow[c] - windLow2[c]) * 0.04f;
                add += rainSig * rainVol * 3200.0f + windLow2[c] * windVol * gust * 26000.0f;
            }
            if (thunderGain > 0.0005f) {
                // Deep low-pass rolling thunder + brief sharper crack at onset
                thunderLow[c] += (noise - thunderLow[c]) * 0.022f;
                thunderLow2[c] += (thunderLow[c] - thunderLow2[c]) * 0.028f;
                add += thunderLow2[c] * thunderGain * 42000.0f + thunderLow[c] * thunderCrack * 9000.0f;
            }
            if (embersVol > 0.001f) {
                emberRumble[c] += (noise - emberRumble[c]) * 0.018f;
                if ((seed & 0x3FFFu) < 3u) {
                    emberPop[c] = noise * 2800.0f;
                }
                emberPop[c] *= 0.94f;
                add += (emberRumble[c] * 3800.0f + emberPop[c]) * embersVol;
            }
            if (oceanSwell > 0.001f) {
                oceanLp[c] += (noise - oceanLp[c]) * (0.04f + 0.14f * oceanSwell);
                add += oceanLp[c] * oceanSwell * 5200.0f;
            }
            add += (c == 0 ? birdSampleL + owlL + dripL : birdSampleR + owlR + dripR) + cricketSample * (c == 0 ? 0.75f : 1.0f) + glacialWhistle + stepSample;

            f32 mixed = (f32) samples[2 * i + c] + add;
            if (reverbAmt > 0.001f) {
                s32 tap1 = (revIdx - (c == 0 ? 1313 : 1697)) & 4095;
                s32 tap2 = (revIdx - (c == 0 ? 2347 : 2851)) & 4095;
                f32 wet = 0.58f * revBuf[tap1][c] + 0.42f * revBuf[tap2][1 - c];
                revDamp[c] += (wet - revDamp[c]) * 0.28f;
                revBuf[revIdx][c] = mixed + revDamp[c] * 0.34f;
                mixed += revDamp[c] * reverbAmt * 0.48f;
            } else {
                revBuf[revIdx][c] = 0.0f;
                revDamp[c] = 0.0f;
            }
            if (underwaterAmt > 0.0005f) {
                uwLow[c] += (mixed - uwLow[c]) * 0.11f;
                mixed = mixed + (uwLow[c] - mixed) * underwaterAmt;
            } else {
                uwLow[c] = mixed;
            }
            s32 v = (s32) mixed;
            samples[2 * i + c] = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
        }
        revIdx = (revIdx + 1) & 4095;
    }
}
