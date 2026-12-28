#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sm64.h"
#include "audio/external.h"
#include "engine/math_util.h"
#include "game/game_init.h"
#include "game/ingame_menu.h"
#include "game/print.h"
#include "game/save_file.h"
#include "game/area.h"
#include "game/segment2.h"
#include "gfx_dimensions.h"

#include "configfile.h"
#include "controls.h"
#include "graphics_options.h"
#include "options_menu.h"
#include "photo_mode.h"
#include "gfx/gfx_sdl.h"
#include "gfx/gfx_bgfx.h"

static s32 sOpen;
static s8 sSelected;
static s8 sPage;
static s8 sStartMenu = -1; // Before the game starts. -1 = not decided yet.
static s8 sLastX, sLastY;
static u8 sHoldTimer;
static s8 sSlot;       // Which of the two keys of an action
static s8 sListening;  // Waiting for the new key

static const char *const sSchemes[] = { "PC game", "Original", "Custom" };
static const char *const sVisualModes[] = { "Classic", "Enhanced", "Custom" };
#ifdef ENABLE_BGFX
static const char *const sQuality[] = { "Low", "Medium", "High", "Maximum", "Custom" };
#endif
static const char *const sOffOn[] = { "Off", "On" };
static const char *const sWeather[] = { "Automatic", "Off", "Light", "Normal", "Heavy" };
#ifdef ENABLE_BGFX
static const char *const sDaytime[] = { "Always day", "Automatic", "Sunset", "Night" };
#endif
static const char *const sGrass[] = { "Off", "Normal", "Dense" };
static const char *const sParticles[] = { "Few", "Normal", "Many" };
#ifdef ENABLE_BGFX
#if defined(__APPLE__)
static const char *const sRenderers[NUM_RENDERERS] = { "Metal", "Old OpenGL" };
#elif defined(__linux__)
static const char *const sRenderers[NUM_RENDERERS] = { "Vulkan", "OpenGL", "Old OpenGL" };
#else
static const char *const sRenderers[NUM_RENDERERS] = { "DirectX 11", "DirectX 12", "OpenGL", "Vulkan", "Old OpenGL" };
#endif
#endif
static const char *const sFrameRate[] = { "30", "60" };
#ifdef HAVE_GFX_SDL
static const char *const sShowFps[] = { "Off", "FPS only", "All" };
#endif
#ifdef ENABLE_BGFX
static const char *const sFilter[] = { "Pixels", "Smooth", "Sharp 4x", "Sharp 8x", "Sharp 16x" };
static const char *const sResolutionHelp[] = {
    "Every pixel of the screen", "75 percent. Faster, sharp text", "60 percent. Faster, sharp text",
    "Half. The fastest, sharp text",
};
#endif
static const char *const sRelief[] = { "Off", "Normal", "Strong" };
static const char *const sCheatCaps[] = { "Off", "Wing", "Metal", "Vanish" };

#ifndef ENABLE_BGFX
// Only the weather works with the other renderers
int texture_packs_count(void) {
    return 1;
}
const char *texture_packs_name(int index) {
    (void) index;
    return "original";
}
#endif

enum OptionType { OPTION_BOOL, OPTION_FULLSCREEN, OPTION_LIST, OPTION_NUMBER, OPTION_SAMPLES, OPTION_PACK, OPTION_RESOLUTION, OPTION_QUALITY,
                  OPTION_MODE, OPTION_SCHEME, INFO_REFRESH_RATE };

enum Page { PAGE_MAIN, PAGE_GRAPHICS, PAGE_CONTROLS, PAGE_GAMEPLAY, PAGE_CHEATS, PAGE_CREDITS, PAGE_SCREEN, PAGE_SCENERY, PAGE_EFFECTS, PAGE_KEYS, PAGE_PAD, PAGE_LEAVE, NUM_PAGES };

static const struct {
    enum Page parent;
    const char *name, *help;
} sPages[NUM_PAGES] = {
    [PAGE_MAIN] = { PAGE_MAIN, "", "" },
    [PAGE_GRAPHICS] = { PAGE_MAIN, "Graphics", "Quality, screen, weather and effects" },
    [PAGE_CONTROLS] = { PAGE_MAIN, "Controls", "Keyboard, mouse, gamepad and camera" },
    [PAGE_GAMEPLAY] = { PAGE_MAIN, "Gameplay", "Extra modes and comfort options" },
    [PAGE_CHEATS] = { PAGE_MAIN, "Cheats", "Optional fun cheats. All off by default" },
    [PAGE_CREDITS] = { PAGE_MAIN, "Credits", "Who made what was used" },
    [PAGE_SCREEN] = { PAGE_GRAPHICS, "More: screen", "Filter, edges and what is shown" },
#ifdef ENABLE_BGFX
    [PAGE_SCENERY] = { PAGE_GRAPHICS, "More: scenery", "Textures, models, shadows and water" },
#endif
    [PAGE_EFFECTS] = { PAGE_GRAPHICS, "More: weather and effects", "Rain, wind, light and colors" },
    [PAGE_KEYS] = { PAGE_CONTROLS, "Keyboard and mouse", "Choose each key" },
    [PAGE_PAD] = { PAGE_CONTROLS, "Gamepad", "Choose each button" },
    [PAGE_LEAVE] = { PAGE_MAIN, "Quit", "" },
};

static const char *const sActions[NUM_ACTIONS] = {
    "Move forward", "Move back", "Move left", "Move right", "Jump", "Attack and grab", "Crouch", "Pause",
    "Camera: up", "Camera: down", "Camera: left", "Camera: right", "Camera: mode",
};

static s32 num_packs(const char *setting);
static const char *pack_name(const char *setting, s32 index);

// Preferred installed pack for Enhanced mode ("Realista" / "Render96", or the first pack found)
static const char *preferred_pack(const char *setting, const char *preferred) {
    s32 count = num_packs(setting);
    for (s32 i = 1; i < count; i++) {
        if (strcmp(pack_name(setting, i), preferred) == 0) {
            return pack_name(setting, i);
        }
    }
    return count > 1 ? pack_name(setting, 1) : "original";
}

// Presets for Classic (0: original 1996 look, all mods/effects off) and Enhanced (1: all mods/effects on)
static const struct { unsigned int *value; unsigned int modes[2]; } sModeLists[] = {
    { &configWeather,      { 1, 0 } }, // Off / Automatic
    { &configDaytime,      { 0, 1 } }, // Always day / Automatic
    { &configAntialiasing, { 1, 4 } },
    { &configFilter,       { 1, 3 } }, // Smooth / Sharp 8x
    { &configRelief,       { 0, 1 } },
    { &configGrass,        { 0, 1 } },
    { &configParticles,    { 0, 1 } },
};
static const struct { bool *value; bool modes[2]; } sModeSwitches[] = {
    { &configFarView,          { false, true } },
    { &configHudModels,        { false, true } },
    { &configTrees,            { false, true } },
    { &configShadows,          { false, true } },
    { &configFootprints,       { false, true } },
    { &configPuddles,          { false, true } },
    { &configTreasures,        { false, true } },
    { &configPlayerWeather,    { false, true } },
    { &configWater,            { false, true } },
    { &configRain,             { false, true } },
    { &configClouds,           { false, true } },
    { &configWind,             { false, true } },
    { &configWindPush,         { false, true } },
    { &configHaze,             { false, true } },
    { &configAmbientOcclusion, { false, true } },
    { &configBloom,            { false, true } },
    { &configRealisticColor,   { false, true } },
    { &configAmbientAudio,     { false, true } },
    { &configRedCoinsHud,      { false, true } },
};

static s32 current_visual_mode(void) {
    const char *tex[2] = { "original", preferred_pack(configTexturePack, "Realista") };
    const char *mod[2] = { "original", preferred_pack(configModelPack, "Render96") };
    for (s32 mode = 0; mode < 2; mode++) {
        bool same = strcmp(configTexturePack, tex[mode]) == 0 && strcmp(configModelPack, mod[mode]) == 0;
        for (size_t i = 0; i < ARRAY_COUNT(sModeLists) && same; i++) {
            same = *sModeLists[i].value == sModeLists[i].modes[mode];
        }
        for (size_t i = 0; i < ARRAY_COUNT(sModeSwitches) && same; i++) {
            same = *sModeSwitches[i].value == sModeSwitches[i].modes[mode];
        }
        if (same) {
            return mode;
        }
    }
    return 2; // Custom
}

static void set_visual_mode(s32 mode) {
    const char *tex = mode == 0 ? "original" : preferred_pack(configTexturePack, "Realista");
    const char *mod = mode == 0 ? "original" : preferred_pack(configModelPack, "Render96");
    snprintf(configTexturePack, TEXTURE_PACK_NAME_SIZE, "%s", tex);
    snprintf(configModelPack, TEXTURE_PACK_NAME_SIZE, "%s", mod);
    for (size_t i = 0; i < ARRAY_COUNT(sModeLists); i++) {
        *sModeLists[i].value = sModeLists[i].modes[mode];
    }
    for (size_t i = 0; i < ARRAY_COUNT(sModeSwitches); i++) {
        *sModeSwitches[i].value = sModeSwitches[i].modes[mode];
    }
}

#ifdef ENABLE_BGFX
// The resolution is apart, on the same page
static const struct { unsigned int *value; unsigned int levels[4]; } sQualityLists[] = {
    { &configAntialiasing, { 1, 2, 4, 4 } },
    { &configFilter, { 1, 2, 3, 4 } },
    { &configRelief, { 0, 1, 1, 1 } },
    { &configGrass, { 0, 1, 1, 2 } },
    { &configParticles, { 0, 1, 1, 2 } },
};
static const struct { bool *value; bool levels[4]; } sQualitySwitches[] = {
    { &configTrees, { false, true, true, true } },
    { &configShadows, { false, true, true, true } },
    { &configWater, { false, true, true, true } },
    { &configPuddles, { false, true, true, true } },
    { &configFootprints, { false, true, true, true } },
    { &configFarView, { false, true, true, true } },
    { &configBloom, { false, true, true, true } },
    { &configAmbientOcclusion, { false, false, true, true } },
};

static s32 current_quality(void) {
    for (s32 level = 0; level < 4; level++) {
        bool same = true;
        for (size_t i = 0; i < ARRAY_COUNT(sQualityLists); i++) {
            same = same && *sQualityLists[i].value == sQualityLists[i].levels[level];
        }
        for (size_t i = 0; i < ARRAY_COUNT(sQualitySwitches); i++) {
            same = same && *sQualitySwitches[i].value == sQualitySwitches[i].levels[level];
        }
        if (same) {
            return level;
        }
    }
    return 4;
}

static void set_quality(s32 level) {
    for (size_t i = 0; i < ARRAY_COUNT(sQualityLists); i++) {
        *sQualityLists[i].value = sQualityLists[i].levels[level];
    }
    for (size_t i = 0; i < ARRAY_COUNT(sQualitySwitches); i++) {
        *sQualitySwitches[i].value = sQualitySwitches[i].levels[level];
    }
}
#endif

#ifdef __APPLE__
#define FULLSCREEN_HELP "Also with Cmd and F"
#elif defined(ENABLE_DX11) || defined(ENABLE_DX12)
#define FULLSCREEN_HELP "Also with Alt and Enter"
#else
#define FULLSCREEN_HELP "Also with F10"
#endif

static const struct {
    enum Page page;
    const char *name;
    enum OptionType type;
    void *value;
    const char *const *labels;
    s32 count;
    const char *help;
} sOptions[] = {
#ifdef ENABLE_BGFX
    { PAGE_MAIN, "Visuals", OPTION_MODE, NULL, NULL, 2, "" },
    { PAGE_GRAPHICS, "Quality", OPTION_QUALITY, NULL, NULL, 4, "Changes several options at once" },
#endif
    { PAGE_GRAPHICS, "Full screen", OPTION_FULLSCREEN, &configFullscreen, sOffOn, 2, FULLSCREEN_HELP },
#ifdef ENABLE_BGFX
    { PAGE_GRAPHICS, "Graphics engine", OPTION_LIST, &configRenderer, sRenderers, NUM_RENDERERS, "All look the same. Change if one fails" },
#endif
#ifdef HAVE_GFX_SDL
    { PAGE_GRAPHICS, "FPS", OPTION_LIST, &configFrameRate, sFrameRate, 2, "Frames per second. 60 is smoother" },
#endif
#ifdef ENABLE_BGFX
    { PAGE_GRAPHICS, "3D resolution", OPTION_RESOLUTION, &configResolution, NULL, 4, "" },
#endif
    { PAGE_GRAPHICS, "Weather", OPTION_LIST, &configWeather, sWeather, 5, "Automatic: depends on the level" },
#ifdef ENABLE_BGFX
    { PAGE_GRAPHICS, "Day and night", OPTION_LIST, &configDaytime, sDaytime, 4, "Castle, levels 1, 2, 12, 13. Day: 20 minutes" },
#endif
    { PAGE_CONTROLS, "Scheme", OPTION_SCHEME, NULL, NULL, 2, "" },
#ifdef HAVE_GFX_SDL
    { PAGE_CONTROLS, "Free camera", OPTION_BOOL, &configFreeCamera, sOffOn, 2, "Turn with the mouse or the right stick" },
#else
    { PAGE_CONTROLS, "Free camera", OPTION_BOOL, &configFreeCamera, sOffOn, 2, "Turn with the right stick" },
#endif
    { PAGE_CONTROLS, "Camera speed", OPTION_NUMBER, &configMouseSpeed, NULL, 10, "Free camera only. From 1 to 10" },
    { PAGE_CONTROLS, "Invert up and down", OPTION_BOOL, &configInvertCamera, sOffOn, 2, "Free camera only" },
    { PAGE_CONTROLS, "Rumble", OPTION_BOOL, &configRumble, sOffOn, 2, "Gamepad vibration on impacts and thunder" },
    { PAGE_GAMEPLAY, "Stay in level", OPTION_BOOL, &configStayInLevel, sOffOn, 2, "Keep playing after collecting a star" },
    { PAGE_GAMEPLAY, "No Game Over", OPTION_BOOL, &configNoGameOver, sOffOn, 2, "Lives never drop below one" },
    { PAGE_GAMEPLAY, "Wall slide", OPTION_BOOL, &configWallSlide, sOffOn, 2, "Gentle slide on walls for easier wall kicks" },
    { PAGE_CHEATS, "Moon jump", OPTION_BOOL, &configCheatMoonJump, sOffOn, 2, "Hold Jump in midair to rise smoothly" },
    { PAGE_CHEATS, "Infinite health", OPTION_BOOL, &configCheatGodMode, sOffOn, 2, "Full health and underwater air at all times" },
    { PAGE_CHEATS, "Super speed", OPTION_BOOL, &configCheatSuperSpeed, sOffOn, 2, "Run and swim much faster" },
    { PAGE_CHEATS, "Super jump", OPTION_BOOL, &configCheatSuperJump, sOffOn, 2, "Higher jumps on every leap" },
    { PAGE_CHEATS, "Force cap", OPTION_LIST, &configCheatCap, sCheatCaps, 4, "Wear Wing, Metal or Vanish cap anywhere" },
    { PAGE_CHEATS, "Infinite cap timer", OPTION_BOOL, &configCheatInfiniteCap, sOffOn, 2, "Active cap power never runs out" },
    { PAGE_CHEATS, "Unlock castle doors", OPTION_BOOL, &configCheatAllDoors, sOffOn, 2, "Open star and key doors without editing your save" },
#ifdef HAVE_GFX_SDL
    { PAGE_SCREEN, "Show on screen", OPTION_LIST, &configShowFps, sShowFps, 3, "FPS, refresh rate, resolution and filter" },
    { PAGE_SCREEN, "Refresh rate", INFO_REFRESH_RATE, NULL, NULL, 0, "Chosen in the system settings" },
#endif
#ifdef ENABLE_BGFX
    { PAGE_SCREEN, "Texture filter", OPTION_LIST, &configFilter, sFilter, 5, "Sharp: better far away. Pixels: like the old days" },
    { PAGE_SCREEN, "Smooth edges", OPTION_SAMPLES, &configAntialiasing, NULL, 3, "Less jagged edges" },
#endif
    { PAGE_SCREEN, "See farther", OPTION_BOOL, &configFarView, sOffOn, 2, "Objects and scenery at any distance" },
    { PAGE_SCREEN, "Animated icons", OPTION_BOOL, &configHudModels, sOffOn, 2, "Head, coin and star in 3D on screen" },
    { PAGE_SCREEN, "Auto-hide HUD", OPTION_BOOL, &configDynamicHud, sOffOn, 2, "Hides counters when nothing changes" },
    { PAGE_SCREEN, "Red coins HUD", OPTION_BOOL, &configRedCoinsHud, sOffOn, 2, "Shows collected red coins during a course" },
    { PAGE_SCREEN, "Speedrun timer", OPTION_BOOL, &configSpeedrunTimer, sOffOn, 2, "Shows a live timer during play" },
    { PAGE_SCREEN, "Menu at start", OPTION_BOOL, &configStartMenu, sOffOn, 2, "Shows the menu before the game" },
#ifdef ENABLE_BGFX
    { PAGE_SCENERY, "Textures", OPTION_PACK, configTexturePack, NULL, 0, "Surfaces made from photographs" },
    { PAGE_SCENERY, "Characters", OPTION_PACK, configModelPack, NULL, 0, "High definition models" },
    { PAGE_SCENERY, "Relief", OPTION_LIST, &configRelief, sRelief, 3, "Depth of the stones and the ground" },
    { PAGE_SCENERY, "3D grass", OPTION_LIST, &configGrass, sGrass, 3, "Moves with the wind and your steps" },
    { PAGE_SCENERY, "Real trees", OPTION_BOOL, &configTrees, sOffOn, 2, "With leaves, wind, rain and snow" },
    { PAGE_SCENERY, "Real shadows", OPTION_BOOL, &configShadows, sOffOn, 2, "In the shape of the characters" },
    { PAGE_SCENERY, "Footprints", OPTION_BOOL, &configFootprints, sOffOn, 2, "And slide marks, on soft ground" },
    { PAGE_SCENERY, "Puddles and mud", OPTION_BOOL, &configPuddles, sOffOn, 2, "When it rains, and the mud stays after" },
    { PAGE_SCENERY, "Stars and coins", OPTION_BOOL, &configTreasures, sOffOn, 2, "Brighter colors, light and sparkles" },
    { PAGE_SCENERY, "Player and weather", OPTION_BOOL, &configPlayerWeather, sOffOn, 2, "Gets wet or snowy, and the cap moves" },
    { PAGE_SCENERY, "Realistic water", OPTION_BOOL, &configWater, sOffOn, 2, "Waves, reflections and depth" },
#endif
    { PAGE_EFFECTS, "Rain", OPTION_BOOL, &configRain, sOffOn, 2, "Only where rain makes sense" },
    { PAGE_EFFECTS, "Moving clouds", OPTION_BOOL, &configClouds, sOffOn, 2, "Move with the wind and darken with rain" },
    { PAGE_EFFECTS, "Wind", OPTION_BOOL, &configWind, sOffOn, 2, "Leaves, sand and gusts" },
    { PAGE_EFFECTS, "Wind pushes", OPTION_BOOL, &configWindPush, sOffOn, 2, "Only strong wind, and only a little" },
    { PAGE_EFFECTS, "Ambient audio", OPTION_BOOL, &configAmbientAudio, sOffOn, 2, "Thunder, birds, crickets and underwater sound" },
#ifdef ENABLE_BGFX
    { PAGE_EFFECTS, "Particles", OPTION_LIST, &configParticles, sParticles, 3, "Drops, flakes, sand, leaves and bubbles" },
    { PAGE_EFFECTS, "Distant haze", OPTION_BOOL, &configHaze, sOffOn, 2, "Gives distance to the mountains" },
    { PAGE_EFFECTS, "Contact shadows", OPTION_BOOL, &configAmbientOcclusion, sOffOn, 2, "Darkens corners and where things touch" },
    { PAGE_EFFECTS, "Glow", OPTION_BOOL, &configBloom, sOffOn, 2, "Light around very bright things" },
    { PAGE_EFFECTS, "Vivid colors", OPTION_BOOL, &configRealisticColor, sOffOn, 2, "More color and contrast" },
#endif
};

#define NUM_OPTIONS ((s32) ARRAY_COUNT(sOptions))

// What a row of the current page does: an option, or one of these
enum { ROW_BACK = -1, ROW_START = -2, ROW_QUIT = -3, ROW_TITLE = -4, ROW_SAVE_LEAVE = -5, ROW_LEAVE = -6, ROW_RESET = -7, ROW_PHOTO = -8, ROW_DISABLE_CHEATS = -9, ROW_PAGE = -100, ROW_ACTION = 100 };
#define MAX_ROWS 24

static s8 sLeaveGame;     // What was chosen: 1 = close the game, 0 = go to the start menu
static s8 sWantsTitle;    // Leave the level for the start menu
static char sToast[80];
static s32 sToastTimer;

static bool is_option(s32 row) {
    return row >= 0 && row < ROW_ACTION;
}

#ifdef ENABLE_BGFX
// The old renderer doesn't know what these are about
static bool needs_effects(s32 option) {
    const void *value = sOptions[option].value;
    return sOptions[option].type == OPTION_MODE || sOptions[option].type == OPTION_QUALITY || value == &configAntialiasing || value == &configFilter || value == &configResolution
           || value == &configDaytime || value == &configParticles || value == &configHaze
           || value == &configAmbientOcclusion || value == &configBloom || value == &configRealisticColor;
}
#endif

static s32 page_rows(s8 *rows) {
    s32 n = 0;

    if (sPage == PAGE_MAIN && sStartMenu == TRUE) {
        rows[n++] = ROW_START;
    }
    for (s32 i = 0; i < NUM_OPTIONS; i++) {
#ifdef ENABLE_BGFX
        if (gfx_bgfx_current() == RENDERER_CLASSIC && needs_effects(i)) {
            continue;
        }
#endif
        if (sOptions[i].page == (enum Page) sPage) {
            rows[n++] = i;
        }
    }
    for (s32 i = PAGE_MAIN + 1; i < PAGE_LEAVE; i++) {
#ifdef ENABLE_BGFX
        if (i == PAGE_SCENERY && gfx_bgfx_current() == RENDERER_CLASSIC) {
            continue; // It can't show any of that
        }
#endif
        if (sPages[i].name != NULL && sPages[i].parent == (enum Page) sPage) {
            rows[n++] = ROW_PAGE + i;
        }
    }
    if (sPage == PAGE_MAIN) {
        if (sStartMenu != TRUE) {
            rows[n++] = ROW_PHOTO;
            rows[n++] = ROW_TITLE;
        }
        rows[n++] = ROW_QUIT;
        if (sStartMenu != TRUE) {
            rows[n++] = ROW_BACK;
        }
        return n;
    }
    if (sPage == PAGE_LEAVE) {
        rows[n++] = ROW_SAVE_LEAVE;
        rows[n++] = ROW_LEAVE;
    } else if (sPage == PAGE_KEYS || sPage == PAGE_PAD) {
        for (s32 i = sPage == PAGE_PAD ? ACTION_FIRST_ON_PAD : 0; i < NUM_ACTIONS; i++) {
            rows[n++] = ROW_ACTION + i;
        }
        rows[n++] = ROW_RESET;
    } else if (sPage == PAGE_CHEATS) {
        rows[n++] = ROW_DISABLE_CHEATS;
    }
    rows[n++] = ROW_BACK;
    return n;
}

// To the character set of the in-game font
static void print_ascii(s16 x, s16 y, const char *text) {
    u8 buf[64];
    s32 n = 0;

    for (; *text != '\0' && n < 63; text++) {
        char c = *text;
        if (c >= '0' && c <= '9') {
            buf[n++] = c - '0';
        } else if (c >= 'A' && c <= 'Z') {
            buf[n++] = c - 'A' + 0x0A;
        } else if (c >= 'a' && c <= 'z') {
            buf[n++] = c - 'a' + 0x24;
        } else {
            switch (c) {
                case '-': buf[n++] = 0x9F; break;
                case '.': buf[n++] = 0x3F; break;
                case ',': buf[n++] = 0x6F; break;
                case '(': buf[n++] = 0xE1; break;
                case ')': buf[n++] = 0xE3; break;
                case ':': buf[n++] = 0xE6; break;
                default:  buf[n++] = 0x9E; break;
            }
        }
    }
    buf[n] = 0xFF;
    print_generic_string(x, y, buf);
}

// Texture and model packs work the same way
static s32 num_packs(const char *setting) {
    return setting == configModelPack ? model_packs_count() : texture_packs_count();
}

static const char *pack_name(const char *setting, s32 index) {
    return setting == configModelPack ? model_packs_name(index) : texture_packs_name(index);
}

static s32 current_pack(const char *setting) {
    for (s32 i = 0; i < num_packs(setting); i++) {
        if (strcmp(pack_name(setting, i), setting) == 0) {
            return i;
        }
    }
    return 0;
}

static void change_option(s32 index, s32 step) {
    s32 value, count = sOptions[index].count;

    switch (sOptions[index].type) {
        case OPTION_BOOL:
            *(bool *) sOptions[index].value ^= 1;
            break;
        case OPTION_FULLSCREEN:
            set_window_fullscreen(!configFullscreen);
            break;
        case INFO_REFRESH_RATE:
            return;
        case OPTION_NUMBER: // From 1, without going around
            value = *(unsigned int *) sOptions[index].value + step;
            if (value < 1 || value > count) {
                return;
            }
            *(unsigned int *) sOptions[index].value = value;
            break;
        case OPTION_SCHEME:
            controls_set_scheme(controls_scheme() == SCHEME_PC ? SCHEME_ORIGINAL : SCHEME_PC);
            break;
        case OPTION_QUALITY:
#ifdef ENABLE_BGFX
            value = current_quality();
            set_quality(value == 4 ? 2 : (value + step + count) % count);
#endif
            break;
        case OPTION_MODE:
            value = current_visual_mode();
            set_visual_mode(value == 2 ? (step < 0 ? 0 : 1) : (value + 1) % 2);
            break;
        case OPTION_LIST:
        case OPTION_RESOLUTION:
            value = *(unsigned int *) sOptions[index].value;
            *(unsigned int *) sOptions[index].value = (value + step + count) % count;
            break;
        case OPTION_SAMPLES: // 1, 2, 4
            value = configAntialiasing >= 4 ? 2 : configAntialiasing >= 2 ? 1 : 0;
            configAntialiasing = 1 << ((value + step + count) % count);
            break;
        case OPTION_PACK:
            count = num_packs(sOptions[index].value);
            value = (current_pack(sOptions[index].value) + step + count) % count;
            snprintf(sOptions[index].value, TEXTURE_PACK_NAME_SIZE, "%s", pack_name(sOptions[index].value, value));
            break;
    }
    play_sound(SOUND_MENU_CHANGE_SELECT, gGlobalSoundSource);
}

#ifdef HAVE_GFX_SDL
static void refresh_rate_text(char *buf, size_t size) {
    if (gfx_sdl_get_refresh_rate() > 0) {
        snprintf(buf, size, "%d Hz", gfx_sdl_get_refresh_rate());
    } else {
        snprintf(buf, size, "-");
    }
}
#endif

#ifdef ENABLE_BGFX
static void resolution_text(char *buf, size_t size) {
    uint32_t width, height;
    gfx_bgfx_get_scene_size(&width, &height);
    snprintf(buf, size, "%ux%u", width, height);
}
#endif

static void option_text(s32 index, char *buf, size_t size) {
    const char *name;

    switch (sOptions[index].type) {
        case OPTION_BOOL:
        case OPTION_FULLSCREEN:
            snprintf(buf, size, "%s", sOffOn[*(bool *) sOptions[index].value]);
            break;
        case OPTION_LIST:
            snprintf(buf, size, "%s", sOptions[index].labels[*(unsigned int *) sOptions[index].value % sOptions[index].count]);
            break;
        case OPTION_NUMBER:
            snprintf(buf, size, "%u", *(unsigned int *) sOptions[index].value);
            break;
        case OPTION_SCHEME:
            snprintf(buf, size, "%s", sSchemes[controls_scheme()]);
            break;
        case OPTION_QUALITY:
#ifdef ENABLE_BGFX
            snprintf(buf, size, "%s", sQuality[current_quality()]);
#endif
            break;
        case OPTION_MODE:
            snprintf(buf, size, "%s", sVisualModes[current_visual_mode()]);
            break;
        case INFO_REFRESH_RATE:
#ifdef HAVE_GFX_SDL
            refresh_rate_text(buf, size);
#endif
            break;
        case OPTION_RESOLUTION:
#ifdef ENABLE_BGFX
            resolution_text(buf, size);
#endif
            break;
        case OPTION_SAMPLES:
            if (configAntialiasing > 1) {
                snprintf(buf, size, "%ux", configAntialiasing);
            } else {
                snprintf(buf, size, "Off");
            }
            break;
        case OPTION_PACK:
            // The folder keeps its name, so that what was already installed still works
            name = pack_name(sOptions[index].value, current_pack(sOptions[index].value));
            snprintf(buf, size, "%.18s", strcmp(name, "Realista") == 0 ? "Realistic" : name);
            break;
    }
}

static const struct {
    bool title;
    const char *text;
} sCredits[] = {
    { true, "Original game" },
    { false, "Super Mario 64, Nintendo, 1996" },
    { true, "Code" },
    { false, "Decompilation: n64decomp" },
    { false, "Computer version: sm64-port" },
    { false, "Fast3D: Emill and MaikelChan" },
    { false, "Window, sound and keyboard: SDL" },
#ifdef ENABLE_BGFX
    { false, "Graphics: bgfx, by Branimir Karadzic" },
#else
    { false, "Graphics: Metal and MetalFX, by Apple" },
#endif
    { true, "Scenery textures" },
    { false, "Poly Haven (polyhaven.com), CC0 license" },
    { false, "Rob Tuytel: sand, snow, brick, planks," },
    { false, "   walls, paving, sandstone, tall grass" },
    { false, "   and tree bark" },
    { false, "Charlotte Baglioni: grass" },
    { false, "Amal Kumar: roof tiles" },
    { false, "Greg Zaal and Dario Barresi: rock" },
    { false, "James Ray Cock, Dario Barresi and" },
    { false, "   Jenelle van Heerden: cliffs" },
    { true, "Icons, skies and other images" },
    { false, "SM64 Reloaded, by GhostlyDark" },
    { true, "Characters and objects" },
    { false, "Render96 ModelPack 3.2" },
    { false, "DorfDork and the Render96 team" },
    { true, "Made for Eight Reds" },
    { false, "Metal renderer, relief, water, grass," },
    { false, "flowers, trees, weather, shadows, prints," },
    { false, "doors, pillars, marble and smooth letters" },
    { true, "Note" },
    { false, "Fan project, not affiliated with Nintendo." },
    { false, "Render96 models and SM64 Reloaded images:" },
    { false, "no stated license, personal use only." },
};
#define NUM_CREDITS ((s32) ARRAY_COUNT(sCredits))
#define CREDITS_SHOWN 8
static s8 sCreditsTop;

static void options_menu_close(void) {
    if (sOpen) {
        sOpen = FALSE;
        controls_set_menu_open(false);
        configfile_save("sm64config.txt");
    }
}

static void open_page(s32 page) {
    sPage = page;
    sSelected = 0;
    sCreditsTop = 0;
    sSlot = 0;
}

static void leave_page(void) {
    play_sound(SOUND_MENU_PAUSE_2, gGlobalSoundSource);
    if (sPage != PAGE_MAIN) {
        // Back to the row that opened it
        s8 rows[MAX_ROWS];
        s32 opener = sPage == PAGE_LEAVE ? (sLeaveGame ? ROW_QUIT : ROW_TITLE) : ROW_PAGE + sPage;
        s32 count;
        open_page(sPages[sPage].parent);
        count = page_rows(rows);
        for (s32 i = 0; i < count; i++) {
            if (rows[i] == opener) {
                sSelected = i;
            }
        }
    } else if (sStartMenu != TRUE) {
        options_menu_close();
    }
}

// Long pages are written smaller
static f32 page_scale(s32 count) {
    return count > 12 ? 0.78f : 1.0f;
}

static f32 row_y(const s8 *rows, s32 count, s32 i) {
    f32 pitch = count > 12 ? 8.6f : count > 11 ? 10.6f : count > 10 ? 12.0f : count > 9 ? 13.0f : count > 8 ? 14.0f : 16.0f;
    // The first and the last rows stand apart
    f32 apart = rows[i] == ROW_START ? 6 : rows[i] == ROW_QUIT || rows[i] == ROW_TITLE || rows[i] == ROW_BACK || rows[i] == ROW_RESET || rows[i] == ROW_DISABLE_CHEATS ? -6 : 0;
    return (count > 12 ? 168 : count > 11 ? 165 : 162) - pitch * (sPage == PAGE_CREDITS ? 7 : i) + (count > 12 ? apart / 2 : apart);
}

#define NAME_X 70
#define VALUE_X 196
#define SECOND_VALUE_X 256

static s32 pointed_row(const s8 *rows, s32 count, f32 x, f32 y) {
    f32 height = count > 1 ? row_y(rows, count, 0) - row_y(rows, count, 1) : 16;
    if (height > 16) {
        height = 16;
    }
    for (s32 i = 0; i < count; i++) {
        f32 bottom = row_y(rows, count, i) - 2;
        if (x > 40 && x < 320 && y >= bottom && y < bottom + height) {
            return i;
        }
    }
    return -1;
}

static void activate(s32 row) {
    if (row >= ROW_ACTION) {
        if (sPage == PAGE_PAD && !controls_has_pad()) {
            play_sound(SOUND_MENU_CAMERA_BUZZ, gGlobalSoundSource);
            return;
        }
        play_sound(SOUND_MENU_CLICK_FILE_SELECT, gGlobalSoundSource);
        controls_listen(sPage == PAGE_PAD);
        sListening = TRUE;
    } else if (is_option(row)) {
        change_option(row, 1);
    } else if (row == ROW_START) {
        play_sound(SOUND_MENU_STAR_SOUND, gGlobalSoundSource);
        options_menu_close();
    } else if (row == ROW_RESET) {
        play_sound(SOUND_MENU_CLICK_FILE_SELECT, gGlobalSoundSource);
        if (sPage == PAGE_PAD) {
            controls_reset_pad();
        } else {
            controls_set_scheme(SCHEME_PC);
        }
    } else if (row == ROW_TITLE || (row == ROW_QUIT && sStartMenu != TRUE)) {
        // There is a game that might not be saved
        play_sound(SOUND_MENU_CLICK_FILE_SELECT, gGlobalSoundSource);
        sLeaveGame = row == ROW_QUIT;
        open_page(PAGE_LEAVE);
    } else if (row == ROW_SAVE_LEAVE || row == ROW_LEAVE) {
        if (row == ROW_SAVE_LEAVE) {
            save_file_do_save(gCurrSaveFileNum - 1);
        } else {
            save_file_load_all(); // Forget what was not saved
        }
        if (sLeaveGame) {
            exit(0);
        }
        play_sound(SOUND_MENU_STAR_SOUND, gGlobalSoundSource);
        sPage = PAGE_MAIN;
        options_menu_close();
        sWantsTitle = TRUE;
    } else if (row == ROW_PHOTO) {
        play_sound(SOUND_MENU_CLICK_FILE_SELECT, gGlobalSoundSource);
        options_menu_close();
        photo_mode_request_from_menu();
    } else if (row == ROW_DISABLE_CHEATS) {
        configCheatMoonJump = false;
        configCheatGodMode = false;
        configCheatSuperSpeed = false;
        configCheatSuperJump = false;
        configCheatCap = 0;
        configCheatInfiniteCap = false;
        configCheatAllDoors = false;
        configfile_save("sm64config.txt");
        play_sound(SOUND_MENU_CLICK_FILE_SELECT, gGlobalSoundSource);
        options_menu_show_toast("All cheats disabled");
    } else if (row == ROW_QUIT) {
        exit(0); // Saves the settings
    } else if (row == ROW_BACK) {
        leave_page();
    } else {
        play_sound(SOUND_MENU_CLICK_FILE_SELECT, gGlobalSoundSource);
        open_page(row - ROW_PAGE);
    }
}

static void handle_input(void) {
    s8 x = gPlayer3Controller->rawStickX > 60 ? 1 : gPlayer3Controller->rawStickX < -60 ? -1 : 0;
    s8 y = gPlayer3Controller->rawStickY > 60 ? 1 : gPlayer3Controller->rawStickY < -60 ? -1 : 0;
    u16 pressed = gPlayer3Controller->buttonPressed;
    u32 keys, newKeys;
    s8 rows[MAX_ROWS];
    s32 count = page_rows(rows);
    s32 row, pointed, wheel;
    f32 pointerX, pointerY;
    bool moved;

    if (sListening) {
        s32 code = controls_listened();
        if (code != 0) {
            sListening = FALSE;
            if (code > 0) {
                controls_bind(sPage == PAGE_PAD, rows[sSelected] - ROW_ACTION, sSlot, code);
            }
            play_sound(code > 0 ? SOUND_MENU_CLICK_FILE_SELECT : SOUND_MENU_PAUSE_2, gGlobalSoundSource);
        }
        return;
    }

    // The arrows, enter and escape do the same whatever the game uses
    keys = controls_menu_keys(&newKeys);
    if (keys & MENU_KEY_RIGHT || gPlayer3Controller->buttonDown & R_CBUTTONS) x = 1;
    if (keys & MENU_KEY_LEFT || gPlayer3Controller->buttonDown & L_CBUTTONS) x = -1;
    if (keys & MENU_KEY_UP || gPlayer3Controller->buttonDown & U_CBUTTONS) y = 1;
    if (keys & MENU_KEY_DOWN || gPlayer3Controller->buttonDown & D_CBUTTONS) y = -1;

    // Repeat when held
    if (x != sLastX || y != sLastY) {
        sHoldTimer = 0;
    } else if (++sHoldTimer >= 12) {
        sHoldTimer = 8;
        sLastX = sLastY = 0;
    }

    moved = controls_menu_pointer(&pointerX, &pointerY, &wheel);
    pointerX = GFX_DIMENSIONS_FROM_LEFT_EDGE(0) + pointerX * (GFX_DIMENSIONS_FROM_RIGHT_EDGE(0) - GFX_DIMENSIONS_FROM_LEFT_EDGE(0));
    pointed = pointed_row(rows, count, pointerX, SCREEN_HEIGHT * (1.0f - pointerY));
    if ((moved || newKeys & MENU_KEY_CLICK) && pointed >= 0) {
        sSelected = pointed;
        if (rows[pointed] >= ROW_ACTION) {
            sSlot = pointerX >= SECOND_VALUE_X - 4;
        }
    }

    row = rows[sSelected];
    if (sPage == PAGE_CREDITS) {
        s32 up = wheel != 0 ? wheel : y != sLastY ? y : 0;
        if (up != 0) {
            s32 top = sCreditsTop - up, last = NUM_CREDITS - CREDITS_SHOWN;
            sCreditsTop = top < 0 ? 0 : top > last ? last : top;
        }
    } else if (y != 0 && y != sLastY) {
        sSelected = (sSelected - y + count) % count;
        play_sound(SOUND_MENU_CHANGE_SELECT, gGlobalSoundSource);
        row = rows[sSelected];
    } else if (x != 0 && x != sLastX && row >= ROW_ACTION) {
        sSlot = x > 0;
        play_sound(SOUND_MENU_CHANGE_SELECT, gGlobalSoundSource);
    } else if (x != 0 && x != sLastX && is_option(row)) {
        change_option(row, x);
    }
    sLastX = x;
    sLastY = y;

    if (newKeys & MENU_KEY_CLICK) {
        if (pointed >= 0) {
            activate(row);
        }
    } else if (newKeys & MENU_KEY_CLEAR && row >= ROW_ACTION) {
        controls_bind(sPage == PAGE_PAD, row - ROW_ACTION, sSlot, 0);
        play_sound(SOUND_MENU_PAUSE_2, gGlobalSoundSource);
    } else if (newKeys & MENU_KEY_OK || pressed & (A_BUTTON | START_BUTTON)) {
        activate(row);
    } else if (newKeys & MENU_KEY_BACK || pressed & (B_BUTTON | R_TRIG)) {
        leave_page();
    }
}

static void set_row_color(s32 selected) {
    if (selected) {
        gDPSetEnvColor(gDisplayListHead++, 255, 220, 60, 255);
    } else {
        gDPSetEnvColor(gDisplayListHead++, 255, 255, 255, 255);
    }
}

static void print_row(f32 y, f32 scale, s32 selected, const char *name, const char *value) {
    set_row_color(selected);
    if (selected) {
        print_ascii(58 / scale, y / scale, "-");
    }
    print_ascii(NAME_X / scale, y / scale, name);
    print_ascii(VALUE_X / scale, y / scale, value);
}

static void print_action_row(f32 y, f32 scale, s32 selected, enum Action action) {
    bool pad = sPage == PAGE_PAD;
    char text[32];

    print_row(y, scale, selected, sActions[action], "");
    for (s32 i = 0; i < 2; i++) {
        controls_code_name(pad, (pad ? configPad : configKeys)[action][i], text, sizeof(text));
        set_row_color(selected && i == sSlot);
        print_ascii((i ? SECOND_VALUE_X : VALUE_X) / scale, y / scale, selected && i == sSlot && sListening ? "..." : text);
    }
}

s32 options_menu_is_open(void) {
    return sOpen;
}

static const char *option_help(s32 index) {
#ifdef ENABLE_BGFX
    if (sOptions[index].type == OPTION_RESOLUTION) {
        uint32_t width, height;
        return gfx_bgfx_get_scene_size(&width, &height) ? sResolutionHelp[configResolution % 4] : "This window is small and uses every pixel";
    }
    if (sOptions[index].value == &configRenderer && configRenderer != gfx_bgfx_current()) {
        return "Close and reopen the game to change";
    }
#endif
    if (sOptions[index].type == OPTION_MODE) {
        switch (current_visual_mode()) {
            case 0: return "Original 1996 look. All mods off (F2 toggles)";
            case 1: return "All mods, shaders and effects on (F2 toggles)";
            default: return "Your own mix. Change for Classic or Enhanced";
        }
    }
    if (sOptions[index].type == OPTION_SCHEME) {
        switch (controls_scheme()) {
            case SCHEME_PC: return "WASD, Space jumps, Shift crouches, Enter pauses";
            case SCHEME_ORIGINAL: return "WASD, L jumps, comma attacks, K crouches";
            default: return "Your own keys. Changing resets to a scheme";
        }
    }
    return sOptions[index].help;
}

extern void create_dl_scale_matrix(s8 pushOp, f32 x, f32 y, f32 z);

static const char *row_help(s32 row) {
    if (row >= ROW_ACTION) {
        return sListening ? (sPage == PAGE_PAD ? "Press the new button" : "Press the key or the mouse button")
               : sPage == PAGE_PAD && !controls_has_pad() ? "Connect a gamepad to change the buttons" : "If already in use, they swap places";
    }
    if (is_option(row)) {
        return option_help(row);
    }
    switch (row) {
        case ROW_SAVE_LEAVE: return "The stars and keys you already have";
        case ROW_LEAVE: return "Keeps what was last saved";
        case ROW_RESET: return sPage == PAGE_PAD ? "Back to the defaults" : "The PC game scheme";
        case ROW_PHOTO: return "Freeze the game and move the camera freely (F3)";
        case ROW_DISABLE_CHEATS: return "Turn off every cheat at once";
        case ROW_BACK: case ROW_START: case ROW_QUIT: case ROW_TITLE: return "";
    }
    return sPages[row - ROW_PAGE].help;
}

static const char *keys_help(void) {
    switch (sPage) {
        case PAGE_CREDITS: return "Arrows or wheel: see more    Esc: back";
        case PAGE_LEAVE: return "Arrows: choose    Enter: confirm";
        case PAGE_KEYS:
        case PAGE_PAD: return sListening ? "Esc: cancel" : "Enter: change    Delete: clear    Esc: back";
        case PAGE_MAIN: return "Arrows or mouse: choose    Enter: open";
    }
    return "Arrows or mouse: choose and change    Esc: back";
}

void options_menu_show_toast(const char *text) {
    if (text == NULL) {
        sToastTimer = 0;
        return;
    }
    snprintf(sToast, sizeof(sToast), "%s", text);
    sToastTimer = 60; // 2 seconds at 30 updates/s
}

void options_menu_poll_hotkeys(void) {
    if (sToastTimer > 0) {
        sToastTimer--;
    }
    if (controls_take_hotkey(KEY_F2)) {
#ifdef ENABLE_BGFX
        if (gfx_bgfx_current() != RENDERER_CLASSIC) {
            s32 next = current_visual_mode() == 0 ? 1 : 0;
            set_visual_mode(next);
            configfile_save("sm64config.txt");
            play_sound(SOUND_MENU_CHANGE_SELECT, gGlobalSoundSource);
            options_menu_show_toast(next == 0 ? "Visuals: Classic" : "Visuals: Enhanced");
        }
#endif
    }
}

void render_performance(void) {
#ifdef HAVE_GFX_SDL
    const f32 scale = 0.62f;
    bool showFps = configShowFps != 0 && !photo_mode_active();
    bool showToast = sToastTimer > 0 && sToast[0] != '\0';

    if (!showFps && !showToast) {
        return;
    }
    gDPSetScissor(gDisplayListHead++, G_SC_NON_INTERLACE, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    create_dl_ortho_matrix();
    create_dl_scale_matrix(MENU_MTX_PUSH, scale, scale, 1.0f);
    gSPDisplayList(gDisplayListHead++, dl_ia_text_begin);
    if (showFps) {
        char text[64] = "";
        size_t n = snprintf(text, sizeof(text), "%d FPS", gfx_sdl_get_fps());
        if (configShowFps > 1) {
            n += snprintf(text + n, sizeof(text) - n, "    ");
            refresh_rate_text(text + n, sizeof(text) - n);
#ifdef ENABLE_BGFX
            if (gfx_bgfx_current() != RENDERER_CLASSIC) {
                n = strlen(text);
                n += snprintf(text + n, sizeof(text) - n, "    ");
                resolution_text(text + n, sizeof(text) - n);
                n = strlen(text);
                snprintf(text + n, sizeof(text) - n, "    Filter: %s", sFilter[configFilter % 5]);
            }
#endif
        }
        // Small and above the lives and stars, with a shadow to be seen on snow
        for (s32 i = 0; i < 2; i++) {
            gDPSetEnvColor(gDisplayListHead++, i * 255, i * 255, i * 255, i ? 255 : 170);
            print_ascii(GFX_DIMENSIONS_FROM_LEFT_EDGE(22) / scale + 1 - i, 229 / scale - 1 + i, text);
        }
    }
    if (showToast) {
        s32 alpha = sToastTimer < 15 ? (sToastTimer * 255) / 15 : 255;
        f32 tx = GFX_DIMENSIONS_FROM_LEFT_EDGE(22) / scale;
        f32 ty = 12 / scale;
        for (s32 i = 0; i < 2; i++) {
            if (i == 0) {
                gDPSetEnvColor(gDisplayListHead++, 0, 0, 0, (alpha * 180) / 255);
            } else {
                gDPSetEnvColor(gDisplayListHead++, 255, 232, 120, alpha);
            }
            print_ascii(tx + 1 - i, ty - 1 + i, sToast);
        }
    }
    gSPDisplayList(gDisplayListHead++, dl_ia_text_end);
    gSPPopMatrix(gDisplayListHead++, G_MTX_MODELVIEW);
#endif
}

static void render_options(void) {
    s8 rows[MAX_ROWS];
    s32 count = page_rows(rows);
    f32 scale = page_scale(count);
    char text[64];

    gSPDisplayList(gDisplayListHead++, dl_ia_text_begin);
    if (sPage != PAGE_MAIN) {
        gDPSetEnvColor(gDisplayListHead++, 160, 200, 235, 255);
        print_ascii(58, 184, sPages[sPage].name);
    }
    if (sPage == PAGE_CREDITS) {
        for (s32 i = 0; i < CREDITS_SHOWN; i++) {
            set_row_color(sCredits[sCreditsTop + i].title);
            print_ascii(sCredits[sCreditsTop + i].title ? 58 : NAME_X, 166 - 14 * i, sCredits[sCreditsTop + i].text);
        }
    }
    create_dl_scale_matrix(MENU_MTX_PUSH, scale, scale, 1.0f);
    for (s32 i = 0; i < count; i++) {
        f32 y = row_y(rows, count, i);
        s32 row = rows[i];
        const char *name;

        if (row >= ROW_ACTION) {
            print_action_row(y, scale, i == sSelected, row - ROW_ACTION);
            continue;
        }
        text[0] = '\0';
        if (is_option(row)) {
            option_text(row, text, sizeof(text));
            name = sOptions[row].name;
        } else {
            switch (row) {
                case ROW_START: name = "Start game"; break;
                case ROW_QUIT: name = "Quit game"; break;
                case ROW_TITLE: name = "Back to main menu"; break;
                case ROW_SAVE_LEAVE: name = "Save and quit"; break;
                case ROW_LEAVE: name = "Quit without saving"; break;
                case ROW_RESET: name = "Reset"; break;
                case ROW_PHOTO: name = "Photo mode"; break;
                case ROW_DISABLE_CHEATS: name = "Disable all cheats"; break;
                case ROW_BACK: name = sPage == PAGE_LEAVE ? "Keep playing" : "Back"; break;
                default: name = sPages[row - ROW_PAGE].name; break;
            }
        }
        print_row(y, scale, i == sSelected, name, text);
    }
    gSPPopMatrix(gDisplayListHead++, G_MTX_MODELVIEW);
    gDPSetEnvColor(gDisplayListHead++, 160, 200, 235, 255);
    print_ascii(58, 24, row_help(rows[sSelected]));
    gDPSetEnvColor(gDisplayListHead++, 200, 200, 200, 255);
    print_ascii(58, 9, keys_help());
    gSPDisplayList(gDisplayListHead++, dl_ia_text_end);
}

s32 options_menu_update_and_render(void) {
    if (!sOpen) {
        gSPDisplayList(gDisplayListHead++, dl_ia_text_begin);
        gDPSetEnvColor(gDisplayListHead++, 255, 255, 255, 220);
        char key[24], text[64];
        controls_code_name(false, configKeys[ACTION_CAMERA_MODE][0], key, sizeof(key));
        snprintf(text, sizeof(text), "Menu, controls and quit: %s", key);
        print_ascii(44, 16, text);
        gSPDisplayList(gDisplayListHead++, dl_ia_text_end);
        if (gPlayer3Controller->buttonPressed & R_TRIG) {
            play_sound(SOUND_MENU_PAUSE, gGlobalSoundSource);
            sOpen = TRUE;
            sHoldTimer = 0;
            open_page(PAGE_MAIN);
            controls_set_menu_open(true);
        }
        return FALSE;
    }

    handle_input();
    print_text_centered(160, 206, "MENU");
    render_options();
    return TRUE;
}

s32 options_menu_wants_title(void) {
    return sWantsTitle;
}

void start_menu_show_again(void) {
    if (sWantsTitle) {
        sWantsTitle = FALSE;
        sStartMenu = sOpen = TRUE;
        open_page(PAGE_MAIN);
        controls_set_menu_open(true);
    }
}

s32 start_menu_update_and_render(void) {
    static Vtx background[] = {
        {{{ 0, 0, -1 }, 0, { 0, 0 }, { 16, 26, 48, 255 }}},
        {{{ 0, 0, -1 }, 0, { 0, 0 }, { 16, 26, 48, 255 }}},
        {{{ 0, SCREEN_HEIGHT, -1 }, 0, { 0, 0 }, { 40, 84, 132, 255 }}},
        {{{ 0, SCREEN_HEIGHT, -1 }, 0, { 0, 0 }, { 40, 84, 132, 255 }}},
    };

    static Vp viewport = {{ { 640, 480, 511, 0 }, { 640, 480, 511, 0 } }};
    static Mtx projection;
    Mat4 identity;

    if (sStartMenu == -1) {
        sStartMenu = sOpen = configStartMenu;
        open_page(PAGE_MAIN);
        controls_set_menu_open(sOpen);
    }
    if (!sStartMenu) {
        return FALSE;
    }

    gSceneEffects.valid = FALSE;
    init_rcp();
    // Normally the level sets these up
    mtxf_identity(identity);
    mtxf_to_mtx(&projection, identity);
    gSPMatrix(gDisplayListHead++, VIRTUAL_TO_PHYSICAL(&projection), G_MTX_PROJECTION | G_MTX_LOAD | G_MTX_NOPUSH);
    gSPViewport(gDisplayListHead++, VIRTUAL_TO_PHYSICAL(&viewport));
    create_dl_ortho_matrix();
    for (s32 i = 0; i < 4; i++) {
        background[i].v.ob[0] = i == 0 || i == 3 ? GFX_DIMENSIONS_FROM_LEFT_EDGE(0) : GFX_DIMENSIONS_FROM_RIGHT_EDGE(0) + 1;
    }
    gDPPipeSync(gDisplayListHead++);
    gDPSetCycleType(gDisplayListHead++, G_CYC_1CYCLE);
    gSPClearGeometryMode(gDisplayListHead++, G_LIGHTING | G_CULL_BOTH | G_ZBUFFER | G_FOG);
    gSPSetGeometryMode(gDisplayListHead++, G_SHADE | G_SHADING_SMOOTH);
    gDPSetRenderMode(gDisplayListHead++, G_RM_OPA_SURF, G_RM_OPA_SURF2);
    gDPSetCombineMode(gDisplayListHead++, G_CC_SHADE, G_CC_SHADE);
    gSPVertex(gDisplayListHead++, VIRTUAL_TO_PHYSICAL(background), 4, 0);
    gSP2Triangles(gDisplayListHead++, 0, 1, 2, 0, 0, 2, 3, 0);

    handle_input();
    print_text_centered(160, 210, "EIGHT REDS");
    if (sPage == PAGE_MAIN) {
        const f32 scale = 0.62f;
        create_dl_scale_matrix(MENU_MTX_PUSH, scale, scale, 1.0f);
        gSPDisplayList(gDisplayListHead++, dl_ia_text_begin);
        gDPSetEnvColor(gDisplayListHead++, 160, 200, 235, 255);
        print_ascii(98 / scale, 196 / scale, "Fan project, not affiliated with Nintendo");
        gSPDisplayList(gDisplayListHead++, dl_ia_text_end);
        gSPPopMatrix(gDisplayListHead++, G_MTX_MODELVIEW);
    }
    render_options();
    render_text_labels();
    render_performance();
    end_master_display_list();

    if (!sOpen) {
        sStartMenu = FALSE; // The game starts in the next frame
    }
    return TRUE;
}
