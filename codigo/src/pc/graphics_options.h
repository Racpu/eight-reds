#ifndef GRAPHICS_OPTIONS_H
#define GRAPHICS_OPTIONS_H

// Settings changed in the graphics menu, and what the game tells the renderer about the current scene.

#include <stdbool.h>
#include <stdint.h>

#define TEXTURE_PACK_NAME_SIZE 64

extern char configTexturePack[TEXTURE_PACK_NAME_SIZE]; // Folder name with spaces as '_'. "original" for none
extern char configModelPack[TEXTURE_PACK_NAME_SIZE];   // Same, for characters and objects
extern unsigned int configWeather;          // 0 = changes by itself to suit the level, 1 = off, 2 = light, 3 = normal, 4 = heavy
extern bool configRain;
extern unsigned int configRelief;           // Of the surfaces in texture packs that have it: 0 = flat, 1 = normal, 2 = strong
extern bool configWind;
extern bool configWindPush;             // Strong wind moves the player
extern bool configClouds;             // Clouds that move, and close when it rains
extern unsigned int configDaytime;    // Where there is day and night: 0 = always day, 1 = it passes, 2 = sunset, 3 = night
extern bool configHaze;
extern bool configAmbientOcclusion;
extern bool configBloom;
extern bool configRealisticColor;
extern bool configWater;                    // Waves, reflections and depth instead of the original texture
extern unsigned int configGrass;            // Blades on the lawns: 0 = none, 1 = normal, 2 = dense
extern bool configShadows;                  // With the shape of the characters instead of round spots
extern bool configFootprints;
extern bool configPlayerWeather;
extern bool configTreasures;            // Stars and coins shine
extern bool configHudModels;            // The star, the coin and the player next to the numbers turn
extern bool configPuddles;              // Puddles and mud
extern bool configTrees;                    // With branches and leaves instead of flat images
extern bool configFarView;                 // Objects and scenery that the original leaves out far away
extern unsigned int configParticles;        // In the air and in the water: 0 = few, 1 = normal, 2 = many
extern bool configAmbientAudio;             // Thunder, birds, crickets, embers and underwater audio
extern bool configDynamicHud;               // Hide HUD counters when nothing changes
extern bool configRumble;                   // Gamepad vibration on impacts and thunder
extern bool configStayInLevel;              // Keep playing after collecting a course star
extern bool configNoGameOver;               // Lives never drop below 1
extern bool configWallSlide;                // Gentle wall-slide for easier wall kicks
extern bool configSpeedrunTimer;            // Live MM:SS.cc timer on screen
extern bool configRedCoinsHud;              // Show collected red coins (x/8) on HUD during play
extern bool configWeatherHud;               // Show compact outdoor time-of-day clock and weather icon on HUD
extern bool configCheatMoonJump;            // Hold Jump in midair to rise smoothly
extern bool configCheatGodMode;             // Infinite health and underwater air
extern bool configCheatSuperSpeed;          // Faster running and swimming
extern bool configCheatSuperJump;           // Higher jump velocity on every leap
extern unsigned int configCheatCap;         // 0 = Off, 1 = Wing, 2 = Metal, 3 = Vanish
extern bool configCheatInfiniteCap;         // Active cap timer never expires
extern bool configCheatAllDoors;            // Open any star door without altering save data
extern unsigned int configLanguage;         // 0=EN, 1=PT-PT, 2=ES-ES, 3=FR-FR, 4=IT-IT, 5=DE-DE
extern bool configStartMenu;                // Show the settings before the game starts
extern unsigned int configAntialiasing;     // Samples per pixel: 1, 2 or 4
extern unsigned int configRenderer;         // enum Renderer in gfx_bgfx.h. Used when the game starts
extern unsigned int configFrameRate;        // 0 = 30 like the original, 1 = 60 with frames in between
extern unsigned int configResolution;       // Of the 3D scene: 0 = that of the screen, 1 = 75%, 2 = 60%, 3 = 50%
extern unsigned int configFilter;           // Of the textures in the scene: 0 = none, 1 = smooth, then 4, 8 and 16 samples at an angle
extern unsigned int configShowFps;          // 0 = no, 1 = frames per second, 2 = refresh rate, resolution and filter too

// Frames drawn for the current update of the game, of which there are 30 per second
extern unsigned int gFramesPerUpdate;

void set_window_fullscreen(bool on);

#define MAX_SCENE_SHADOWS 64

// Under a character or an object
struct SceneShadow {
    float position[3];          // On the ground
    float radius;
    float opacity;
    float height;               // Of the object above the ground
};

// A character or an object whose shadow has its shape
struct SceneCaster {
    float floor;                // Height of the ground below
    float base, final_base;     // Height of its lowest part, now and in the last frame of the update
    float opacity;
};
#define MAX_SCENE_CASTERS 256   // The first one means none
#define SHADOW_AREA 1700.0f     // Half of the size of the square around the center where there are such shadows

enum PrintKind { PRINT_SAND, PRINT_SNOW, PRINT_GRASS, PRINT_EARTH, PRINT_MUD, PRINT_ROUND = 8, PRINT_SLIDE = 16, PRINT_SLIDE_FEET = 24, PRINT_CRATER = 32 };
struct ScenePrint {
    float position[3], strength;
    float forward[3], side;     // 1 = left foot, -1 = right foot
    float normal[3], kind;      // PRINT_ROUND is added when he fell on his behind. Then the side is any number.
    // Of pieces of a track that he slid (PRINT_SLIDE is added, or PRINT_SLIDE_FEET), whose side is half of the length:
    float cut[2];               // How the ends lean to fit to the next piece, as the slope over its width
    float along;                // How long the track is before this
    float ends;                 // 1: the track begins here, 2: it ends here. Both can be added.
};
#define MAX_SCENE_PRINTS 576    // The last 256 are such pieces
// Where the grass is still pressed flat by him. The place and half the width, then the other end and how much.
struct FlatTrack { float from[4], to[4]; };
#define MAX_FLAT_TRACKS 10

enum TreeKind { TREE_KIND_NONE, TREE_KIND_BROADLEAF, TREE_KIND_FIR, TREE_KIND_SNOWY_FIR, TREE_KIND_PALM };
struct SceneTree {
    float position[3], scale;
    int kind;
};
#define MAX_SCENE_TREES 255

// Puddles outside the castle are at places chosen by hand: flat and low, at the sides of the paths and not in the way.
// x, z and radius. The shaders get the same list.
#define CASTLE_POOLS \
    { -7100, 1700, 340 }, { -6650, -1350, 300 }, { 5850, -1000, 230 }, { -4150, 2450, 230 }, { -2500, 4050, 260 }, \
    { -300, 4500, 170 }, { -3500, 350, 180 }, { 2700, 100, 210 }, { 900, 750, 140 }, \
    { -600, 1700, 210 }, { -2600, 1300, 160 }, { -5700, 2000, 220 }, { -5600, 3700, 250 }, { 6900, -1400, 220 }, { 5800, -4700, 190 }
#define NUM_CASTLE_POOLS 15

// Flowers grow on its lawns, around these places: x, z and radius
#define CASTLE_FLOWERS \
    { -4950, 1350, 300 }, { -5600, 250, 330 }, { -5000, 2950, 290 }, { -6250, -650, 300 }, { -6500, 3000, 320 }, { -5700, -1900, 260 }, \
    { -2050, 2100, 270 }, { -1000, 1250, 230 }, { 250, 2000, 280 }, { -1300, 2900, 270 }, { 1500, 1650, 230 }, { 6450, -650, 280 }, \
    { 6000, -2050, 260 }, { 5900, -3700, 260 }
#define NUM_CASTLE_FLOWERS 14

// Stars and coins, which shine
struct SceneTreasure {
    float position[3], last[3]; // Their middle, now and in the update before
    float radius;
    int kind;                   // From 0 on: star, yellow, blue and red coin
};
#define MAX_SCENE_TREASURES 128

enum SceneWeatherKind { SCENE_WEATHER_NONE, SCENE_WEATHER_RAIN, SCENE_WEATHER_SNOW, SCENE_WEATHER_SAND, SCENE_WEATHER_EMBERS, SCENE_WEATHER_SKY, SCENE_WEATHER_CAVE };
enum BurstKind { BURST_WATER, BURST_SNOW, BURST_SAND, BURST_EARTH, BURST_WATERFALL, BURST_MUD, BURST_GRASS, BURST_BREATH, BURST_ASH, BURST_BUBBLES, BURST_SNOW_PLUNGE, BURST_SNOW_POPOUT };

#define PARTICLE_GROUPS 8           // With speeds of their own
#define PARTICLE_CELLS 64           // On each side of the square around the camera where the height of the ground is known
#define PARTICLE_CELL_SIZE 56.0f
#define PARTICLE_WRAP 8192.0f
#define MAX_PARTICLE_BURSTS 24

struct ParticleCell {
    float height, slope[2], water;  // At its center. Water: 1 if that is what is there
};
struct SceneLeaf {
    float position[3], size;
    float normal[3], lies;          // Of the ground, and 0 to 1: how far it has settled on it
    float turn[3];                  // Angles while it falls
    int color;
};
#define MAX_SCENE_LEAVES 1400
struct ParticleBurst {
    float position[3], start, strength;
    int kind;
};
// What is in the air or in the water
struct SceneParticles {
    bool visible, underwater;
    bool halfway;                   // Drawing the frame between two updates
    int weather;                    // enum SceneWeatherKind
    float amount;                   // 0 to 1
    float leaves;                   // 0 to about 1
    float gust;                     // 0 to 1: strength of current wind gust sweeping leaves
    float time, seconds_per_update;
    float wind[3];                  // Units per update, like the steps
    float travel[PARTICLE_GROUPS][3], step[PARTICLE_GROUPS][3];
    float pollen_travel[3], pollen_step[3];
    int num_leaves;
    struct SceneLeaf leaf[MAX_SCENE_LEAVES], leaf_last[MAX_SCENE_LEAVES]; // Now and in the update before
    float light[3], tint[3];
    float water_level;
    int first_cell[2];
    struct ParticleCell cells[PARTICLE_CELLS][PARTICLE_CELLS];
    uint8_t ground_kind[PARTICLE_CELLS][PARTICLE_CELLS]; // enum GroundKind for accurate grass/snow/sand wildlife placement
    bool soft[PARTICLE_CELLS][PARTICLE_CELLS]; // Grass or earth. Only known at night.
    struct ParticleBurst bursts[MAX_PARTICLE_BURSTS];
};

// A window, torch, star/coin/amp point light, or ambient light source
struct SceneLamp {
    float position[3], facing[3];
    float half_width, half_height;
    float color[3];             // Custom light color when kind == 2 (dynamic point light)
    float reach;                // Custom radius when kind == 2
    int kind;                   // 0 = window/torch/lava (legacy), 2 = colored point light
};
#define MAX_SCENE_LAMPS 48
// The time of day
struct SceneDay {
    bool active;                // Only in some levels. Then what follows is not that of the original:
    float top[3], horizon[3];   // Of the sky
    float haze[3], own_haze;
    float cloud[3], under[3];
    float keep, add[3];         // Of the picture of the sky
    float sun[3], moon[3];      // Directions in the world. Below the horizon they aren't seen.
    float bright;
    int num_lamps;
    struct SceneLamp lamps[MAX_SCENE_LAMPS];
    // Always valid
    float light[3];             // The scene is multiplied by it
    float light_from[3];        // Direction in the world
    float lean[2];              // Of shadows: how far they go for each unit of height, against x and z
    float shadow;               // How strong they are
    float night;                // 0 to 1
};

#define MAX_PUDDLE_RIPPLES 8
struct PuddleRipple {
    float x, z;
    float age;      // Seconds since created (<= 0 means inactive)
    float strength; // 0.4 for a step, up to 1.7 for a ground pound
};

#define MAX_SCENE_WATER_BOMBS 16
struct SceneWaterBomb {
    float pos[3], last_pos[3];
    float scale[3], last_scale[3];
    float pitch, yaw, phase;
};

struct SceneEffects {
    bool valid;                 // A 3D scene with the camera parameters below is being drawn
    float near, far, tan_half_fov;
    float haze_color[3];
    float haze_density;         // Per world unit
    float wetness;              // 0 to 1: rain dulls the light
    float flowers, droop;       // 0 to 1: how far they are open, and how much they hang in the rain
    float storm;                // 0 to 1: how dark rain clouds are. What is far away gets dark too.
    float puddles, mud;         // 0 to 1: how much water and mud the rain has left on the ground
    bool chosen_pools;          // They are at the places in CASTLE_POOLS
    struct PuddleRipple puddle_ripples[MAX_PUDDLE_RIPPLES];
    float sun[3];               // Direction to it, as seen by the camera
    float axes[3][3];           // The directions of x, y and z in the world, as seen by the camera
    float camera[3];            // In the world
    bool underwater;            // The camera is
    bool open_sky;
    int vista_biome;            // 0 = none, 1 = Castle Valley, 2 = Meadow, 3 = Sky Kingdom, 4 = Snow Peaks, 5 = Desert, 6 = Ocean Archipelago
    int vista_level;            // 0 = generic, 1 = Castle, 2 = BOB, 3 = WF, 4 = TTM, 5 = THI, 6 = CCM, 7 = SL, 8 = Sky/RR, 9 = SSL, 10 = BBH, 11 = Courtyard, 12 = JRB
    float vista_sea_y;          // True 3D world-space sea level for ocean-skybox levels (zero pitch drift!)
    bool bird_scare_sound;      // One-shot trigger for gentle SOUND_GENERAL_BIRDS_FLY_AWAY when Mario startles a flock
    int castle_portal;          // 0 = none, 1 = outside looking into castle, 2 = inside looking out onto bridge & garden
    float god_rays;             // 0 to 1: outdoor atmospheric sunbeam strength
    float castle_sun[4];        // x, y, z, strength of Castle Grand Hall skylight volumetric sunbeam
    float heat_haze;            // 0 to 1: shimmering hot air in lava levels
    float dof_strength;         // 0 to 1: Photo Mode bokeh depth of field
    float dof_focus;            // Focal distance in world units for Photo Mode DoF
    int photo_filter;           // 0 = Natural, 1 = Warm, 2 = Cool, 3 = Cinema, 4 = Vivid, 5 = Noir
    float wind;                 // 0 to 1
    float snow;                 // 0 to 1: lies on what is outside
    float clouds;               // 0 to 1: the sky is closed
    float cloud_cover;          // 0 to 1: fair-weather cloud amount (0 = clear cloudless sky)
    float cloud_travel[2], cloud_step[2]; // In sizes of a cloud, and per update
    float sky_turn, sky_turn_step; // Of the picture of the sky, in units of 65536 for a whole turn
    float dust;                 // 0 to 1: sand in the air
    struct SceneDay day;
    bool fading;                // There are objects between the tags for fading
    int num_shadows;
    struct SceneShadow shadows[MAX_SCENE_SHADOWS];
    float shadow_center[3];
    int num_casters;
    struct SceneCaster casters[MAX_SCENE_CASTERS];
    float player[3];             // His middle
    float player_wet[2];         // 0 to 1: his legs, and the rest of him
    float player_snow;           // 0 to 1: lies on him
    float player_mud[2];         // 0 to 1: on his feet and legs, and on the rest of him
    float player_water;          // Height of the water where he is
    float player_sway[2][3];     // How far the top of his cap is bent in the world: in the update before, and now
    float player_flutter;        // 0 to 1: how much the air shakes it
    int num_trees;
    struct SceneTree trees[MAX_SCENE_TREES];
    int num_treasures;
    struct SceneTreasure treasures[MAX_SCENE_TREASURES];
    int num_water_bombs;
    struct SceneWaterBomb water_bombs[MAX_SCENE_WATER_BOMBS];
    int num_prints;
    struct ScenePrint prints[MAX_SCENE_PRINTS];
    int num_flat_tracks;
    struct FlatTrack flat_tracks[MAX_FLAT_TRACKS];
    struct SceneParticles particles;
};
extern struct SceneEffects gSceneEffects;

// Haze and fog are never much brighter than the clouds of a storm. What is dark already stays as it is.
#define STORM_HAZE 0.32f
static inline float storm_dims(const float color[3]) {
    float brightness = 0.3f * color[0] + 0.55f * color[1] + 0.15f * color[2];
    return brightness > STORM_HAZE ? 1.0f - gSceneEffects.storm * (1.0f - STORM_HAZE / brightness) : 1.0f;
}
extern bool gCanFadeObjects;       // The renderer knows the tags for fading

extern bool gCanCastShadows;       // The renderer knows the tag for casters

extern bool gCanDrawParticles;     // The renderer draws gSceneEffects.particles

extern bool gCanDrawPuddles;       // The renderer shows gSceneEffects.puddles and mud

extern bool gCanDrawClouds;        // The renderer knows the tag for the sky

extern bool gCanDrawTrees;         // The renderer knows the tag for trees

// Tag of the no-op display list command between the 3D scene and the HUD
#define GFX_TAG_SCENE_END 0x5343454E
// Around a see-through object that is drawn as if it was solid. The lowest byte of the second tag is its opacity.
#define GFX_TAG_FADE_BEGIN 0x46414442
#define GFX_TAG_FADE_END 0x46414500
// What follows belongs to the caster in the lowest byte
#define GFX_TAG_CASTER 0x43415300
// What follows belongs to the player, with one of these in the lowest byte
#define GFX_TAG_PLAYER 0x4D415200
enum BodyPart { BODY_PART_NONE, BODY_PART_BODY, BODY_PART_HEAD_WITH_CAP, BODY_PART_THIGH, BODY_PART_SHIN, BODY_PART_FOOT,
                 // Not his, but drawn in a similar way. In the order of the kinds of SceneTreasure.
                 BODY_PART_STAR, BODY_PART_YELLOW_COIN, BODY_PART_BLUE_COIN, BODY_PART_RED_COIN,
                 BODY_PART_PAINTED_METAL, BODY_PART_METAL_MARIO, BODY_PART_VANISH_MARIO }; // Cannons & special caps
// Draws the tree in the lowest byte
#define GFX_TAG_TREE 0x54524500
// Clouds over the background in the lowest byte
#define GFX_TAG_SKY 0x534B5900

// Implemented by the renderer. Pack 0 is the original textures.
int texture_packs_count(void);
const char *texture_packs_name(int index);
int model_packs_count(void);
const char *model_packs_name(int index);

#endif
