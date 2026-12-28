#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <time.h>

#include "sm64.h"
#include "audio/external.h"
#include "engine/math_util.h"
#include "game/area.h"
#include "game/camera.h"
#include "game/game_init.h"
#include "game/ingame_menu.h"
#include "game/level_update.h"

#include "controls.h"
#include "graphics_options.h"
#include "options_menu.h"
#include "photo_mode.h"

extern s16 gMenuMode;

static bool sActive;
static bool sRequestedFromMenu;
static bool sHideUi;
static bool sScreenshotPending;
static int sDofMode; // 0 = off, 1 = soft, 2 = strong
static unsigned int sOrigDaytime, sOrigWeather;
static Vec3f sPos;
static f32 sYaw, sPitch; // In SM64 angle units (65536 = full circle)
static f32 sFov = 45.0f;
static uint32_t sPrevPad;

static f32 clampf(f32 x, f32 lo, f32 hi) {
    return x < lo ? lo : x > hi ? hi : x;
}

static bool can_enter(void) {
    return !options_menu_is_open() && gMenuMode == MENU_MODE_NONE && gCurrDemoInput == NULL
           && gCurrentArea != NULL && gCurrentArea->camera != NULL
           && gMarioState != NULL && gMarioState->marioObj != NULL;
}

static void enter_photo_mode(void) {
    f32 dist = 0.0f;
    s16 pitch = 0, yaw = 0;

    vec3f_copy(sPos, gLakituState.pos);
    vec3f_get_dist_and_angle(gLakituState.pos, gLakituState.focus, &dist, &pitch, &yaw);
    sYaw = (f32) yaw;
    sPitch = clampf((f32) pitch, -14500.0f, 14500.0f);
    sFov = 45.0f;
    sDofMode = 0;
    sHideUi = false;
    sOrigDaytime = configDaytime;
    sOrigWeather = configWeather;
    gSceneEffects.dof_strength = 0.0f;
    sActive = true;
    controls_set_photo_mode(true);
    controls_get_pad_state(NULL, NULL, NULL, NULL, &sPrevPad);
    play_sound(SOUND_MENU_CAMERA_ZOOM_IN, gGlobalSoundSource);
    options_menu_show_toast("Photo: WASD fly, T time, G weather, F bokeh, P PNG, F3 exit");
}

static void exit_photo_mode(void) {
    if (!sActive) {
        return;
    }
    sActive = false;
    sHideUi = false;
    sDofMode = 0;
    configDaytime = sOrigDaytime;
    configWeather = sOrigWeather;
    gSceneEffects.dof_strength = 0.0f;
    controls_set_photo_mode(false);
    gLakituState.skipCameraInterpolationTimestamp = gGlobalTimer;
    play_sound(SOUND_MENU_CAMERA_ZOOM_OUT, gGlobalSoundSource);
    options_menu_show_toast(NULL);
}

bool photo_mode_take_screenshot(char *path, size_t size) {
    if (!sScreenshotPending) {
        return false;
    }
    sScreenshotPending = false;
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    static int sShotSeq;
    sShotSeq++;
    if (t != NULL) {
        snprintf(path, size, "screenshots/eight-reds-%04d%02d%02d-%02d%02d%02d-%02d.png",
                 t->tm_year + 1900, t->tm_mon + 1, t->tm_mday, t->tm_hour, t->tm_min, t->tm_sec, sShotSeq % 100);
    } else {
        snprintf(path, size, "screenshots/eight-reds-%04d.png", sShotSeq);
    }
    return true;
}

bool photo_mode_active(void) {
    return sActive;
}

void photo_mode_request_from_menu(void) {
    sRequestedFromMenu = true;
}

bool photo_mode_consume_menu_request(void) {
    if (!sRequestedFromMenu) {
        return false;
    }
    sRequestedFromMenu = false;
    return true;
}

void photo_mode_update(void) {
    if (!sActive) {
        if (sRequestedFromMenu && can_enter()) {
            sRequestedFromMenu = false;
            enter_photo_mode();
            return;
        }
        if (controls_take_hotkey(KEY_F3) && can_enter()) {
            enter_photo_mode();
        }
        if (controls_take_hotkey(KEY_F12)) {
            sScreenshotPending = true;
            play_sound(SOUND_MENU_CLICK_FILE_SELECT, gGlobalSoundSource);
            options_menu_show_toast("Saved screenshot to screenshots/");
        }
        return;
    }

    // Leave cleanly if level state disappeared
    if (gCurrentArea == NULL || gCurrentArea->camera == NULL || gMarioState == NULL || gMarioState->marioObj == NULL) {
        exit_photo_mode();
        return;
    }

    f32 lx = 0.0f, ly = 0.0f;
    uint32_t pad = 0;
    controls_get_pad_state(&lx, &ly, NULL, NULL, &pad);
    uint32_t padNew = pad & ~sPrevPad;
    sPrevPad = pad;

    if (controls_take_hotkey(KEY_F3) || controls_take_hotkey(KEY_ESCAPE)
        || (padNew & ((1u << PAD_B) | (1u << PAD_START)))) {
        exit_photo_mode();
        return;
    }

    // Look around with mouse, right stick, or arrow keys
    f32 turn = 0.0f, tilt = 0.0f;
    controls_take_camera(&turn, &tilt);
    if (controls_key_down(KEY_LEFT))  turn -= 520.0f;
    if (controls_key_down(KEY_RIGHT)) turn += 520.0f;
    if (controls_key_down(KEY_UP))    tilt -= 380.0f;
    if (controls_key_down(KEY_DOWN))  tilt += 380.0f;
    sYaw -= turn;
    sPitch = clampf(sPitch - tilt, -14500.0f, 14500.0f);
    if (sYaw > 65536.0f || sYaw < -65536.0f) {
        sYaw -= sYaw > 0.0f ? 65536.0f : -65536.0f;
    }

    // Zoom (FOV) via mouse wheel or D-pad up/down; R resets zoom
    int wheel = controls_take_wheel();
    if (wheel != 0) {
        sFov = clampf(sFov - (f32) wheel * 2.5f, 18.0f, 78.0f);
    }
    if (pad & (1u << PAD_UP)) {
        sFov = clampf(sFov - 1.2f, 18.0f, 78.0f);
    }
    if (pad & (1u << PAD_DOWN)) {
        sFov = clampf(sFov + 1.2f, 18.0f, 78.0f);
    }
    if (controls_take_hotkey(KEY_R)) {
        sFov = 45.0f;
    }

    // Live Photo Mode creative tools: Time of day (T / Y), Weather (G / Left), Bokeh DoF (F / Right), Hide UI (H), Screenshot (P / F12)
    if (controls_take_hotkey(KEY_T) || (padNew & (1u << PAD_Y))) {
        static const char *sDayLabels[4] = { "Time: Always day", "Time: Automatic", "Time: Sunset", "Time: Night" };
        configDaytime = (configDaytime + 1) % 4;
        play_sound(SOUND_MENU_CHANGE_SELECT, gGlobalSoundSource);
        if (!sHideUi) {
            options_menu_show_toast(sDayLabels[configDaytime]);
        }
    }
    if (controls_take_hotkey(KEY_G) || (padNew & (1u << PAD_LEFT))) {
        static const char *sWeatherLabels[5] = { "Weather: Automatic", "Weather: Clear", "Weather: Light", "Weather: Normal", "Weather: Heavy" };
        configWeather = (configWeather + 1) % 5;
        play_sound(SOUND_MENU_CHANGE_SELECT, gGlobalSoundSource);
        if (!sHideUi) {
            options_menu_show_toast(sWeatherLabels[configWeather]);
        }
    }
    if (controls_take_hotkey(KEY_F) || (padNew & (1u << PAD_RIGHT))) {
        static const char *sDofLabels[3] = { "Bokeh DoF: Off", "Bokeh DoF: Soft", "Bokeh DoF: Strong" };
        sDofMode = (sDofMode + 1) % 3;
        play_sound(SOUND_MENU_CHANGE_SELECT, gGlobalSoundSource);
        if (!sHideUi) {
            options_menu_show_toast(sDofLabels[sDofMode]);
        }
    }
    if (controls_take_hotkey(KEY_H)) {
        sHideUi = !sHideUi;
        options_menu_show_toast(sHideUi ? NULL : "Photo UI visible (H to hide)");
    }
    if (controls_take_hotkey(KEY_P) || controls_take_hotkey(KEY_F12) || (padNew & (1u << PAD_BACK))) {
        sScreenshotPending = true;
        play_sound(SOUND_MENU_CLICK_FILE_SELECT, gGlobalSoundSource);
        if (!sHideUi) {
            options_menu_show_toast("Saved PNG to screenshots/");
        }
    }
    if (sDofMode > 0 && gMarioState != NULL) {
        f32 dx = sPos[0] - gMarioState->pos[0];
        f32 dy = sPos[1] - (gMarioState->pos[1] + 65.0f);
        f32 dz = sPos[2] - gMarioState->pos[2];
        gSceneEffects.dof_focus = sqrtf(dx * dx + dy * dy + dz * dz);
        gSceneEffects.dof_strength = sDofMode == 1 ? 0.52f : 0.95f;
    } else {
        gSceneEffects.dof_strength = 0.0f;
    }

    // Compute forward, right, and vertical flight vectors
    s16 yaw = (s16) (s32) sYaw;
    s16 pitch = (s16) (s32) sPitch;
    f32 cp = coss(pitch), sp = sins(pitch);
    f32 sy = sins(yaw), cy = coss(yaw);
    Vec3f fwd = { cp * sy, sp, cp * cy };
    Vec3f right = { -cy, 0.0f, sy };

    f32 moveFwd = ly;
    f32 moveRight = lx;
    f32 moveUp = 0.0f;

    if (controls_key_down(KEY_W)) moveFwd += 1.0f;
    if (controls_key_down(KEY_S)) moveFwd -= 1.0f;
    if (controls_key_down(KEY_D)) moveRight += 1.0f;
    if (controls_key_down(KEY_A)) moveRight -= 1.0f;
    if (controls_key_down(KEY_SPACE) || controls_key_down(KEY_E) || (pad & ((1u << PAD_RT) | (1u << PAD_A)))) {
        moveUp += 1.0f;
    }
    if (controls_key_down(KEY_LSHIFT) || controls_key_down(KEY_Q) || (pad & ((1u << PAD_LT) | (1u << PAD_X)))) {
        moveUp -= 1.0f;
    }

    f32 speed = 34.0f;
    if (controls_key_down(KEY_RSHIFT) || controls_key_down(KEY_MOUSE + 1) || (pad & (1u << PAD_LB))) {
        speed *= 2.5f;
    } else if (controls_key_down(KEY_MOUSE + 3) || (pad & (1u << PAD_RB))) {
        speed *= 0.35f;
    }

    for (s32 i = 0; i < 3; i++) {
        sPos[i] += (fwd[i] * moveFwd + right[i] * moveRight) * speed;
    }
    sPos[1] += moveUp * speed;
}

void photo_mode_apply_camera(Vec3f pos, Vec3f focus) {
    s16 yaw = (s16) (s32) sYaw;
    s16 pitch = (s16) (s32) sPitch;
    f32 cp = coss(pitch), sp = sins(pitch);
    Vec3f fwd = { cp * sins(yaw), sp, cp * coss(yaw) };

    for (s32 i = 0; i < 3; i++) {
        pos[i] = sPos[i];
        focus[i] = sPos[i] + fwd[i] * 500.0f;
    }
}

f32 photo_mode_fov(void) {
    return sFov;
}
