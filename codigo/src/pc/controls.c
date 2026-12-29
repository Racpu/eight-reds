#include <math.h>
#include <stdio.h>
#include <string.h>

#include "sm64.h"
#include "game/area.h"
#include "game/game_init.h"
#include "game/ingame_menu.h"
#include "game/level_update.h"
extern s16 gMenuMode; // MENU_MODE_NONE while playing

#include "controls.h"
#include "graphics_options.h"
#include "gfx/gfx_sdl.h"

#if defined(_WIN32) || defined(_WIN64)
extern void controller_xinput_rumble(float low, float high, uint32_t ms);
#else
extern void controller_sdl_rumble(float low, float high, uint32_t ms);
#endif

#define STICK_UP 0x80000
#define STICK_DOWN 0x40000
#define STICK_RIGHT 0x20000
#define STICK_LEFT 0x10000

static const unsigned int sPcKeys[NUM_ACTIONS][2] = {
    [ACTION_UP] = { 0x11 },             // W A S D
    [ACTION_DOWN] = { 0x1F },
    [ACTION_LEFT] = { 0x1E },
    [ACTION_RIGHT] = { 0x20 },
    [ACTION_JUMP] = { 0x39 },           // Space
    [ACTION_ATTACK] = { KEY_MOUSE + 1, 0x12 }, // or E
    [ACTION_CROUCH] = { 0x2A, 0x1D },   // Left shift, left control
    [ACTION_PAUSE] = { 0x1C },          // Enter, and escape always
    [ACTION_CAMERA_UP] = { 0x148 },     // Arrows
    [ACTION_CAMERA_DOWN] = { 0x150 },
    [ACTION_CAMERA_LEFT] = { 0x14B },
    [ACTION_CAMERA_RIGHT] = { 0x14D },
    [ACTION_CAMERA_MODE] = { 0x13, KEY_MOUSE + 2 }, // R
};
static const unsigned int sOriginalKeys[NUM_ACTIONS][2] = {
    { 0x11 }, { 0x1F }, { 0x1E }, { 0x20 }, { 0x26 }, { 0x33 }, { 0x25 }, { 0x39 }, { 0x148 }, { 0x150 }, { 0x14B }, { 0x14D }, { 0x36 },
};
#define PAD_DEFAULTS { \
    [ACTION_JUMP] = { PAD_A }, [ACTION_ATTACK] = { PAD_X, PAD_B }, [ACTION_CROUCH] = { PAD_LT, PAD_LB }, [ACTION_PAUSE] = { PAD_START }, \
    [ACTION_CAMERA_UP] = { PAD_RIGHT_STICK_UP }, [ACTION_CAMERA_DOWN] = { PAD_RIGHT_STICK_DOWN }, \
    [ACTION_CAMERA_LEFT] = { PAD_RIGHT_STICK_LEFT }, [ACTION_CAMERA_RIGHT] = { PAD_RIGHT_STICK_RIGHT }, [ACTION_CAMERA_MODE] = { PAD_RT, PAD_RB } }
static const unsigned int sPadDefaults[NUM_ACTIONS][2] = PAD_DEFAULTS;

unsigned int configKeys[NUM_ACTIONS][2]; // Set by configfile_load
unsigned int configPad[NUM_ACTIONS][2] = PAD_DEFAULTS;
bool configFreeCamera = false;
bool configInvertCamera = false;
unsigned int configMouseSpeed = 5;

static const u32 sMasks[NUM_ACTIONS] = {
    STICK_UP, STICK_DOWN, STICK_LEFT, STICK_RIGHT, A_BUTTON, B_BUTTON, Z_TRIG, START_BUTTON, U_CBUTTONS, D_CBUTTONS, L_CBUTTONS, R_CBUTTONS, R_TRIG,
};

static bool sDown[NUM_KEYS];
static bool sIgnored[NUM_KEYS];  // Until it is let go: it did something in the menu
static bool sNewKeys[NUM_KEYS];  // Pressed since the menu last asked, also if already let go
static bool sHotkeys[NUM_KEYS];  // Global hotkeys (F2, F3, Esc in photo mode)
static bool sMenuOpen;
static bool sPhotoMode;
static uint32_t sPadDown, sPadIgnored;
static uint32_t sMenuDown;
static bool sHasPad;
static float sMouseX, sMouseY, sStickX, sStickY; // For the camera
static float sPadLeftX, sPadLeftY, sPadRightX, sPadRightY;
static float sPointerX, sPointerY;
static int sWheel;
static bool sPointerMoved;
static enum { LISTEN_NO, LISTEN_KEY, LISTEN_PAD, LISTEN_DONE } sListen;
static int sListened;

enum ControlScheme controls_scheme(void) {
    if (memcmp(configKeys, sPcKeys, sizeof(configKeys)) == 0) {
        return SCHEME_PC;
    }
    return memcmp(configKeys, sOriginalKeys, sizeof(configKeys)) == 0 ? SCHEME_ORIGINAL : SCHEME_OWN;
}

void controls_set_scheme(enum ControlScheme scheme) {
    memcpy(configKeys, scheme == SCHEME_ORIGINAL ? sOriginalKeys : sPcKeys, sizeof(configKeys));
    configFreeCamera = scheme == SCHEME_PC;
}

void controls_reset_pad(void) {
    memcpy(configPad, sPadDefaults, sizeof(configPad));
}

void controls_bind(bool pad, enum Action action, int slot, unsigned int code) {
    unsigned int(*all)[2] = pad ? configPad : configKeys;
    unsigned int old = all[action][slot];

    for (int i = 0; i < NUM_ACTIONS && code != 0; i++) {
        for (int k = 0; k < 2; k++) {
            if (all[i][k] == code) {
                all[i][k] = old;
            }
        }
    }
    all[action][slot] = code;
}

void controls_code_name(bool pad, unsigned int code, char *buf, size_t size) {
    static const char *const padNames[NUM_PAD_BUTTONS] = {
        "-", "A", "B", "X", "Y", "LB", "RB", "LT", "RT", "Start", "Back", "L3", "R3", "D-pad up", "D-pad down", "D-pad left", "D-pad right",
        "Stick up", "Stick down", "Stick left", "Stick right",
    };
    static const char *const mouse[] = { "Mouse", "Mouse left", "Mouse mid", "Mouse right", "Mouse 4", "Mouse 5" };
    static const char letters[] = "\0\0" "1234567890\0\0\0\0QWERTYUIOP\0\0\0\0ASDFGHJKL\0\0\0\0\0ZXCVBNM";
    static const struct { u16 code; const char *name; } others[] = {
        { 0x01, "Esc" }, { 0x0E, "Backspace" }, { 0x0F, "Tab" }, { 0x1C, "Enter" }, { 0x1D, "Left Ctrl" }, { 0x2A, "Left Shift" }, { 0x36, "Right Shift" },
        { 0x38, "Left Alt" }, { 0x39, "Space" }, { 0x3A, "Caps" }, { 0x11D, "Right Ctrl" }, { 0x138, "Right Alt" }, { 0x11C, "Num Enter" },
        { 0x148, "Up" }, { 0x150, "Down" }, { 0x14B, "Left" }, { 0x14D, "Right" }, { 0x147, "Home" }, { 0x14F, "End" },
        { 0x149, "Page up" }, { 0x151, "Page down" }, { 0x152, "Insert" }, { 0x153, "Delete" }, { 0x47, "Num 7" }, { 0x48, "Num 8" },
        { 0x49, "Num 9" }, { 0x4B, "Num 4" }, { 0x4C, "Num 5" }, { 0x4D, "Num 6" }, { 0x4F, "Num 1" }, { 0x50, "Num 2" }, { 0x51, "Num 3" },
        { 0x52, "Num 0" }, { 0x53, "Num dot" }, { 0x4A, "Num minus" }, { 0x4E, "Num plus" }, { 0x5B, "Left Cmd" }, { 0x5C, "Right Cmd" },
        { 0x57, "F11" }, { 0x58, "F12" },
    };
    static const struct { const char *character, *name; } signs[] = {
        { ",", "Comma" }, { ".", "Period" }, { "-", "Hyphen" }, { ";", "Semicolon" }, { "/", "Slash" }, { "'", "Apostrophe" }, { "=", "Equals" },
        { "+", "Plus" }, { "<", "Less than" }, { "[", "Bracket [" }, { "`", "Accent" }, { "\\", "Backslash" }, { "\xC3\xA7", "C cedilla" },
        { "\xC3\x87", "C cedilla" }, { "~", "Tilde" }, { "\xC2\xBA", "Ordinal" }, { "\xC2\xB4", "Accent" }, { "#", "Hash" },
    };

    if (pad) {
        snprintf(buf, size, "%s", code < NUM_PAD_BUTTONS ? padNames[code] : "-");
        return;
    }
    if (code == 0 || code >= NUM_KEYS) {
        snprintf(buf, size, "-");
        return;
    }
    if (code >= KEY_MOUSE) {
        snprintf(buf, size, "%s", code - KEY_MOUSE < ARRAY_COUNT(mouse) ? mouse[code - KEY_MOUSE] : "Mouse");
        return;
    }
    for (size_t i = 0; i < ARRAY_COUNT(others); i++) {
        if (others[i].code == code) {
            snprintf(buf, size, "%s", others[i].name);
            return;
        }
    }
    if (code >= 0x3B && code <= 0x44) {
        snprintf(buf, size, "F%d", (int) (code - 0x3B + 1));
        return;
    }
#ifdef HAVE_GFX_SDL
    // As written on the keyboard that is used, which may not be the American one
    const char *name = gfx_sdl_key_name(code);
    if (name[0] != '\0' && name[1] == '\0' && ((name[0] >= 'A' && name[0] <= 'Z') || (name[0] >= '0' && name[0] <= '9'))) {
        snprintf(buf, size, "%s", name);
        return;
    }
    for (size_t i = 0; i < ARRAY_COUNT(signs); i++) {
        if (strcmp(signs[i].character, name) == 0) {
            snprintf(buf, size, "%s", signs[i].name);
            return;
        }
    }
#else
    (void) signs;
#endif
    if (code < sizeof(letters) && letters[code] != '\0') {
        snprintf(buf, size, "%c", letters[code]);
    } else {
        snprintf(buf, size, "Key %u", code);
    }
}

bool controls_key(int code, bool down) {
    if (code <= 0 || code >= NUM_KEYS) {
        return false;
    }
    if (down && !sDown[code]) {
        if (sListen == LISTEN_KEY || (sListen == LISTEN_PAD && code == KEY_ESCAPE)) {
            sListened = code == KEY_ESCAPE ? -1 : code;
            sListen = LISTEN_DONE;
            sIgnored[code] = true;
        } else {
            sNewKeys[code] = true;
            sHotkeys[code] = true;
        }
    }
    sDown[code] = down;
    if (!down) {
        sIgnored[code] = false;
    }
    return true;
}

void controls_all_keys_up(void) {
    memset(sDown, 0, sizeof(sDown));
    memset(sIgnored, 0, sizeof(sIgnored));
}

void controls_mouse_moved(float dx, float dy) {
    sMouseX += dx;
    sMouseY += dy;
}

void controls_pointer(float x, float y, int wheel) {
    sPointerMoved |= x != sPointerX || y != sPointerY;
    sPointerX = x;
    sPointerY = y;
    sWheel += wheel;
}

// While the level is played, and not in a menu or before the game
static bool playing(void) {
    return !sMenuOpen && gMenuMode == MENU_MODE_NONE && gMarioState != NULL && gMarioState->marioObj != NULL && gCurrentArea != NULL
           && gCurrentArea->camera != NULL && gCurrDemoInput == NULL;
}

bool controls_wants_mouse(void) {
    return (sPhotoMode && !sMenuOpen) || (configFreeCamera && playing());
}

bool controls_shows_pointer(void) {
    return sMenuOpen;
}

static void add_stick(OSContPad *pad, u32 held) {
    pad->button |= held & 0xFFFF;
    if ((held & (STICK_LEFT | STICK_RIGHT)) == STICK_LEFT) pad->stick_x = -128;
    if ((held & (STICK_LEFT | STICK_RIGHT)) == STICK_RIGHT) pad->stick_x = 127;
    if ((held & (STICK_UP | STICK_DOWN)) == STICK_DOWN) pad->stick_y = -128;
    if ((held & (STICK_UP | STICK_DOWN)) == STICK_UP) pad->stick_y = 127;
}

void controls_read_keyboard(OSContPad *pad) {
    u32 held = 0;

    if (sListen != LISTEN_NO || sPhotoMode) {
        return;
    }
    for (int i = 0; i < NUM_ACTIONS; i++) {
        for (int k = 0; k < 2; k++) {
            unsigned int code = configKeys[i][k];
            // Clicks and escape have their own meaning in the menu
            if (code != 0 && code < NUM_KEYS && sDown[code] && !sIgnored[code] && !(sMenuOpen && (code >= KEY_MOUSE || code == KEY_ESCAPE))) {
                held |= sMasks[i];
            }
        }
    }
    if (sDown[KEY_ESCAPE] && !sIgnored[KEY_ESCAPE] && !sMenuOpen) {
        held |= START_BUTTON;
    }
    add_stick(pad, held);
}

void controls_read_pad(OSContPad *pad, uint32_t buttons, float left_x, float left_y, float right_x, float right_y) {
    const float deadzone = 0.15f;
    u32 held = 0;

    if (right_y > 0.5f) buttons |= 1u << PAD_RIGHT_STICK_UP;
    if (right_y < -0.5f) buttons |= 1u << PAD_RIGHT_STICK_DOWN;
    if (right_x < -0.5f) buttons |= 1u << PAD_RIGHT_STICK_LEFT;
    if (right_x > 0.5f) buttons |= 1u << PAD_RIGHT_STICK_RIGHT;
    sHasPad = true;
    if (sListen == LISTEN_PAD) {
        uint32_t new = buttons & ~sPadDown;
        for (int i = 1; i < NUM_PAD_BUTTONS && sListen == LISTEN_PAD; i++) {
            if (new & (1u << i)) {
                sListened = i;
                sListen = LISTEN_DONE;
                sPadIgnored |= 1u << i;
            }
        }
    }
    sPadDown = buttons;
    sPadLeftX = fabsf(left_x) > deadzone ? left_x : 0.0f;
    sPadLeftY = fabsf(left_y) > deadzone ? left_y : 0.0f;
    sPadRightX = fabsf(right_x) > deadzone ? right_x : 0.0f;
    sPadRightY = fabsf(right_y) > deadzone ? right_y : 0.0f;
    sPadIgnored &= buttons;
    buttons &= ~sPadIgnored;
    if (sListen != LISTEN_NO) {
        return;
    }
    if (sPhotoMode) {
        sStickX = sPadRightX;
        sStickY = sPadRightY;
        return;
    }
    if (configFreeCamera && playing()) {
        // As far as it is pushed, instead of steps
        buttons &= ~(1u << PAD_RIGHT_STICK_UP | 1u << PAD_RIGHT_STICK_DOWN | 1u << PAD_RIGHT_STICK_LEFT | 1u << PAD_RIGHT_STICK_RIGHT);
        sStickX = fabsf(right_x) > deadzone ? right_x : 0.0f;
        sStickY = fabsf(right_y) > deadzone ? right_y : 0.0f;
    }
    for (int i = 0; i < NUM_ACTIONS && !sMenuOpen; i++) {
        for (int k = 0; k < 2; k++) {
            if (configPad[i][k] != PAD_NONE && configPad[i][k] < NUM_PAD_BUTTONS && (buttons & (1u << configPad[i][k]))) {
                held |= sMasks[i];
            }
        }
    }
    add_stick(pad, held);
    if (left_x * left_x + left_y * left_y > deadzone * deadzone) {
        pad->stick_x = left_x * 80.0f;
        pad->stick_y = left_y * 80.0f;
    }
}

void controls_set_menu_open(bool open) {
    if (open == sMenuOpen) {
        return;
    }
    sMenuOpen = open;
    sListen = LISTEN_NO;
    // What opened or closed it does nothing else
    memcpy(sIgnored, sDown, sizeof(sIgnored));
    memset(sNewKeys, 0, sizeof(sNewKeys));
    sPadIgnored = sPadDown;
    sMenuDown = ~0u;
    sWheel = 0;
    sPointerMoved = false;
    sMouseX = sMouseY = 0;
}

uint32_t controls_menu_keys(uint32_t *pressed) {
    static const struct { u16 key, bits; } keys[] = {
        { 0x148, MENU_KEY_UP }, { 0x150, MENU_KEY_DOWN }, { 0x14B, MENU_KEY_LEFT }, { 0x14D, MENU_KEY_RIGHT }, { 0x1C, MENU_KEY_OK },
        { 0x11C, MENU_KEY_OK }, { 0x39, MENU_KEY_OK }, { KEY_ESCAPE, MENU_KEY_BACK }, { KEY_MOUSE + 3, MENU_KEY_BACK },
        { 0x0E, MENU_KEY_CLEAR }, { 0x153, MENU_KEY_CLEAR }, { KEY_MOUSE + 1, MENU_KEY_CLICK },
    };
    static const struct { u16 button, bits; } buttons[] = {
        { PAD_UP, MENU_KEY_UP }, { PAD_DOWN, MENU_KEY_DOWN }, { PAD_LEFT, MENU_KEY_LEFT }, { PAD_RIGHT, MENU_KEY_RIGHT },
        { PAD_A, MENU_KEY_OK }, { PAD_START, MENU_KEY_OK }, { PAD_B, MENU_KEY_BACK }, { PAD_Y, MENU_KEY_CLEAR },
    };
    uint32_t held = 0, new = 0;

    for (size_t i = 0; i < ARRAY_COUNT(keys); i++) {
        held |= sDown[keys[i].key] && !sIgnored[keys[i].key] ? keys[i].bits : 0;
        new |= sNewKeys[keys[i].key] ? keys[i].bits : 0;
    }
    for (size_t i = 0; i < ARRAY_COUNT(buttons); i++) {
        held |= sPadDown & ~sPadIgnored & (1u << buttons[i].button) ? buttons[i].bits : 0;
    }
    memset(sNewKeys, 0, sizeof(sNewKeys));
    *pressed = new | (held & ~sMenuDown);
    sMenuDown = held;
    return held;
}

bool controls_menu_pointer(float *x, float *y, int *wheel) {
    bool moved = sPointerMoved;
    *x = sPointerX;
    *y = sPointerY;
    *wheel = sWheel;
    sWheel = 0;
    sPointerMoved = false;
    return moved;
}

bool controls_has_pad(void) {
    return sHasPad;
}

void controls_listen(bool pad) {
    sListen = pad ? LISTEN_PAD : LISTEN_KEY;
    sListened = 0;
}

int controls_listened(void) {
    if (sListen != LISTEN_DONE) {
        return 0;
    }
    sListen = LISTEN_NO;
    memset(sNewKeys, 0, sizeof(sNewKeys));
    sMenuDown = ~0u;
    return sListened;
}

void controls_take_camera(float *yaw, float *pitch) {
    float speed = configMouseSpeed < 1 ? 1 : configMouseSpeed > 10 ? 10 : configMouseSpeed;
    float x = sMouseX * 5.0f * speed + sStickX * 200.0f * speed, y = sMouseY * 4.0f * speed - sStickY * 130.0f * speed;

    *yaw = x;
    *pitch = configInvertCamera ? -y : y;
    sMouseX = sMouseY = sStickX = sStickY = 0;
}

bool controls_take_hotkey(int code) {
    if (code <= 0 || code >= NUM_KEYS || !sHotkeys[code]) {
        return false;
    }
    sHotkeys[code] = false;
    return true;
}

bool controls_key_down(int code) {
    return code > 0 && code < NUM_KEYS && sDown[code] && !sIgnored[code];
}

int controls_take_wheel(void) {
    int w = sWheel;
    sWheel = 0;
    return w;
}

void controls_get_pad_state(float *lx, float *ly, float *rx, float *ry, uint32_t *buttons) {
    if (lx != NULL) *lx = sPadLeftX;
    if (ly != NULL) *ly = sPadLeftY;
    if (rx != NULL) *rx = sPadRightX;
    if (ry != NULL) *ry = sPadRightY;
    if (buttons != NULL) *buttons = sPadDown & ~sPadIgnored;
}

void controls_set_photo_mode(bool active) {
    if (active == sPhotoMode) {
        return;
    }
    sPhotoMode = active;
    if (active) {
        memcpy(sIgnored, sDown, sizeof(sIgnored));
        sPadIgnored = sPadDown;
    } else {
        memset(sIgnored, 0, sizeof(sIgnored));
        sIgnored[KEY_ESCAPE] = sDown[KEY_ESCAPE];
        sIgnored[KEY_F3] = sDown[KEY_F3];
        sPadIgnored = sPadDown & ((1u << PAD_B) | (1u << PAD_START));
    }
    memset(sNewKeys, 0, sizeof(sNewKeys));
    memset(sHotkeys, 0, sizeof(sHotkeys));
    sWheel = 0;
    sMouseX = sMouseY = sStickX = sStickY = 0;
}

void controls_rumble(float low, float high, uint32_t ms) {
    if (!configRumble || ms == 0) {
        return;
    }
    if (low < 0.0f) low = 0.0f;
    if (low > 1.0f) low = 1.0f;
    if (high < 0.0f) high = 0.0f;
    if (high > 1.0f) high = 1.0f;
#if defined(_WIN32) || defined(_WIN64)
    controller_xinput_rumble(low, high, ms);
#else
    controller_sdl_rumble(low, high, ms);
#endif
}
