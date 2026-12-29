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
#include "daytime.h"
#include "graphics_options.h"
#include "options_menu.h"
#include "photo_mode.h"

extern s16 gMenuMode;

static bool sActive;
static bool sRequestedFromMenu;
static bool sHideUi;
static bool sScreenshotPending;
static int sDofMode; // 0 = off, 1 = subtle, 2 = medium, 3 = strong
static int sCamMode; // 0 = free, 1 = smooth flyover, 2 = cinematic orbit around Mario
static int sFilterMode; // 0 = Natural, 1 = Golden, 2 = Cool Alpine, 3 = Cinema, 4 = Vivid, 5 = Noir
static unsigned int sOrigDaytime, sOrigWeather;
static f32 sOrigTime;
static bool sScrubbedTime;
static Vec3f sPos, sVel;
static f32 sYaw, sPitch, sYawVel, sPitchVel; // In SM64 angle units (65536 = full circle)
static f32 sOrbitAngle, sOrbitRadius, sOrbitHeight, sOrbitSpeed;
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
    sCamMode = 0;
    sFilterMode = 0;
    sVel[0] = sVel[1] = sVel[2] = 0.0f;
    sYawVel = sPitchVel = 0.0f;
    sOrbitAngle = 0.0f;
    sOrbitRadius = 460.0f;
    sOrbitHeight = 150.0f;
    sOrbitSpeed = 0.011f;
    sHideUi = false;
    sOrigDaytime = configDaytime;
    sOrigWeather = configWeather;
    sOrigTime = daytime_get_time();
    sScrubbedTime = false;
    gSceneEffects.dof_strength = 0.0f;
    gSceneEffects.photo_filter = 0;
    sActive = true;
    controls_set_photo_mode(true);
    controls_get_pad_state(NULL, NULL, NULL, NULL, &sPrevPad);
    play_sound(SOUND_MENU_CAMERA_ZOOM_IN, gGlobalSoundSource);
    options_menu_show_toast("Photo: WASD fly, C cam, T/Z/X time, G weather, F bokeh, V filter, P PNG");
}

static void exit_photo_mode(void) {
    if (!sActive) {
        return;
    }
    sActive = false;
    sHideUi = false;
    sDofMode = 0;
    sCamMode = 0;
    sFilterMode = 0;
    sVel[0] = sVel[1] = sVel[2] = 0.0f;
    sYawVel = sPitchVel = 0.0f;
    configDaytime = sOrigDaytime;
    configWeather = sOrigWeather;
    if (sScrubbedTime) {
        daytime_set_time(sOrigTime);
        sScrubbedTime = false;
    }
    gSceneEffects.dof_strength = 0.0f;
    gSceneEffects.photo_filter = 0;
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
    if (sCamMode == 1) {
        // Silky damped cinematic flyover rotation
        sYawVel += (-turn * 0.35f - sYawVel) * 0.16f;
        sPitchVel += (-tilt * 0.35f - sPitchVel) * 0.16f;
        sYaw += sYawVel;
        sPitch = clampf(sPitch + sPitchVel, -14500.0f, 14500.0f);
    } else if (sCamMode == 0) {
        sYaw -= turn;
        sPitch = clampf(sPitch - tilt, -14500.0f, 14500.0f);
    } else {
        // In orbit mode, mouse/arrows gently nudge orbit angle & elevation
        sOrbitAngle -= turn * 0.00018f;
        sOrbitHeight = clampf(sOrbitHeight + tilt * 0.08f, -120.0f, 1200.0f);
    }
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

    // Cycle cinematic camera mode: Free / Smooth flyover / Auto-Orbit (C / R3)
    if (controls_take_hotkey(KEY_C) || (padNew & (1u << PAD_R3))) {
        static const char *sCamLabels[3] = { "Camera: Free", "Camera: Smooth flyover", "Camera: Cinematic orbit" };
        sCamMode = (sCamMode + 1) % 3;
        sVel[0] = sVel[1] = sVel[2] = 0.0f;
        sYawVel = sPitchVel = 0.0f;
        if (sCamMode == 2 && gMarioState != NULL) {
            f32 dx = sPos[0] - gMarioState->pos[0];
            f32 dz = sPos[2] - gMarioState->pos[2];
            sOrbitRadius = clampf(sqrtf(dx * dx + dz * dz), 160.0f, 2200.0f);
            sOrbitHeight = clampf(sPos[1] - (gMarioState->pos[1] + 65.0f), -80.0f, 1200.0f);
            sOrbitAngle = atan2f(dx, dz);
            sOrbitSpeed = 0.011f;
        }
        play_sound(SOUND_MENU_CHANGE_SELECT, gGlobalSoundSource);
        if (!sHideUi) {
            options_menu_show_toast(sCamLabels[sCamMode]);
        }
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
    // Smooth live 24-hour sun/moon scrubbing with Z (earlier) / X (later)
    if (controls_key_down(KEY_Z) || controls_key_down(KEY_X)) {
        f32 dir = controls_key_down(KEY_X) ? 1.0f : -1.0f;
        configDaytime = 1; // Switch to dynamic cycle so sun, shadows & sky respond smoothly
        daytime_set_time(daytime_get_time() + dir * 0.0028f);
        sScrubbedTime = true;
        if (!sHideUi) {
            static char sClockToast[32];
            s32 hr = 12, mn = 0;
            daytime_get_clock_hm(&hr, &mn);
            snprintf(sClockToast, sizeof(sClockToast), "Time: %02d:%02d (Z / X)", hr, mn);
            options_menu_show_toast(sClockToast);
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
        static const char *sDofLabels[4] = { "Bokeh DoF: Off", "Bokeh DoF: Subtle", "Bokeh DoF: Medium", "Bokeh DoF: Strong" };
        sDofMode = (sDofMode + 1) % 4;
        play_sound(SOUND_MENU_CHANGE_SELECT, gGlobalSoundSource);
        if (!sHideUi) {
            options_menu_show_toast(sDofLabels[sDofMode]);
        }
    }
    if (controls_take_hotkey(KEY_V) || (padNew & (1u << PAD_L3))) {
        static const char *sFilterLabels[6] = {
            "Filter: Natural", "Filter: Warm Golden", "Filter: Cool Alpine",
            "Filter: Cinema", "Filter: Vivid", "Filter: Classic Noir"
        };
        sFilterMode = (sFilterMode + 1) % 6;
        gSceneEffects.photo_filter = sFilterMode;
        play_sound(SOUND_MENU_CHANGE_SELECT, gGlobalSoundSource);
        if (!sHideUi) {
            options_menu_show_toast(sFilterLabels[sFilterMode]);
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
        gSceneEffects.dof_strength = sDofMode == 1 ? 0.30f : sDofMode == 2 ? 0.62f : 0.96f;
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

    if (sCamMode == 2 && gMarioState != NULL) {
        // Auto-Orbit smoothly circles around Mario for trailer-style cinematic shots
        sOrbitRadius = clampf(sOrbitRadius - moveFwd * speed * 0.45f, 120.0f, 3200.0f);
        sOrbitHeight = clampf(sOrbitHeight + moveUp * speed * 0.40f, -120.0f, 1600.0f);
        if (fabsf(moveRight) > 0.05f) {
            sOrbitSpeed = clampf(sOrbitSpeed + moveRight * 0.0008f, -0.045f, 0.045f);
        }
        sOrbitAngle += sOrbitSpeed;
        f32 targetX = gMarioState->pos[0] + sinf(sOrbitAngle) * sOrbitRadius;
        f32 targetY = gMarioState->pos[1] + 65.0f + sOrbitHeight;
        f32 targetZ = gMarioState->pos[2] + cosf(sOrbitAngle) * sOrbitRadius;
        sPos[0] += (targetX - sPos[0]) * 0.14f;
        sPos[1] += (targetY - sPos[1]) * 0.14f;
        sPos[2] += (targetZ - sPos[2]) * 0.14f;
        Vec3f focusPt = { gMarioState->pos[0], gMarioState->pos[1] + 68.0f, gMarioState->pos[2] };
        f32 dist = 0.0f;
        s16 oPitch = 0, oYaw = 0;
        vec3f_get_dist_and_angle(sPos, focusPt, &dist, &oPitch, &oYaw);
        sYaw = (f32) oYaw;
        sPitch = clampf((f32) oPitch, -14500.0f, 14500.0f);
    } else if (sCamMode == 1) {
        // Silky damped flyover velocity with gentle cinematic inertia
        f32 desired[3] = {
            (fwd[0] * moveFwd + right[0] * moveRight) * speed * 0.85f,
            (fwd[1] * moveFwd + moveUp) * speed * 0.85f,
            (fwd[2] * moveFwd + right[2] * moveRight) * speed * 0.85f,
        };
        for (s32 i = 0; i < 3; i++) {
            sVel[i] += (desired[i] - sVel[i]) * 0.10f;
            sPos[i] += sVel[i];
        }
    } else {
        for (s32 i = 0; i < 3; i++) {
            sPos[i] += (fwd[i] * moveFwd + right[i] * moveRight) * speed;
        }
        sPos[1] += moveUp * speed;
    }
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
