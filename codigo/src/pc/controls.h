#ifndef CONTROLS_H
#define CONTROLS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <ultra64.h>

// What the keys, the mouse and the buttons of a gamepad do. Each action has two of each.

enum Action {
    ACTION_UP, ACTION_DOWN, ACTION_LEFT, ACTION_RIGHT, ACTION_JUMP, ACTION_ATTACK, ACTION_CROUCH, ACTION_PAUSE,
    ACTION_CAMERA_UP, ACTION_CAMERA_DOWN, ACTION_CAMERA_LEFT, ACTION_CAMERA_RIGHT, ACTION_CAMERA_MODE, NUM_ACTIONS
};
#define ACTION_FIRST_ON_PAD ACTION_JUMP // The left stick moves him

// Keys are PC scancodes, with 0x100 for the extended ones. 0 = none.
#define KEY_ESCAPE 0x01     // Always pauses, and goes back in the menu
#define KEY_MOUSE 0x200     // + 1 left, 2 middle, 3 right, 4 and 5 on the side
#define NUM_KEYS 0x208

enum PadButton {
    PAD_NONE, PAD_A, PAD_B, PAD_X, PAD_Y, PAD_LB, PAD_RB, PAD_LT, PAD_RT, PAD_START, PAD_BACK, PAD_L3, PAD_R3,
    PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_RIGHT_STICK_UP, PAD_RIGHT_STICK_DOWN, PAD_RIGHT_STICK_LEFT, PAD_RIGHT_STICK_RIGHT,
    NUM_PAD_BUTTONS
};

extern unsigned int configKeys[NUM_ACTIONS][2];
extern unsigned int configPad[NUM_ACTIONS][2];
extern bool configFreeCamera;            // Turned with the mouse and the right stick
extern bool configInvertCamera;
extern unsigned int configMouseSpeed;    // 1 to 10

enum ControlScheme { SCHEME_PC, SCHEME_ORIGINAL, SCHEME_OWN };
enum ControlScheme controls_scheme(void);
void controls_set_scheme(enum ControlScheme scheme);
void controls_reset_pad(void);
void controls_bind(bool pad, enum Action action, int slot, unsigned int code); // What had it before gets the old one
void controls_code_name(bool pad, unsigned int code, char *buf, size_t size);

// From the window and the gamepad
bool controls_key(int code, bool down);
void controls_all_keys_up(void);
void controls_mouse_moved(float dx, float dy);                         // While it is captured
void controls_pointer(float x, float y, int wheel);                    // Otherwise. 0 to 1 from the top left
bool controls_wants_mouse(void);                                       // Whether to capture it
bool controls_shows_pointer(void);
void controls_read_keyboard(OSContPad *pad);
void controls_read_pad(OSContPad *pad, uint32_t buttons, float left_x, float left_y, float right_x, float right_y); // 1 << PadButton, and -1 to 1

// For the menu, whatever is set
enum { MENU_KEY_UP = 1, MENU_KEY_DOWN = 2, MENU_KEY_LEFT = 4, MENU_KEY_RIGHT = 8, MENU_KEY_OK = 16, MENU_KEY_BACK = 32, MENU_KEY_CLEAR = 64, MENU_KEY_CLICK = 128 };
void controls_set_menu_open(bool open);
uint32_t controls_menu_keys(uint32_t *pressed); // Held, and new ones
bool controls_menu_pointer(float *x, float *y, int *wheel); // Whether it moved
bool controls_has_pad(void);
void controls_listen(bool pad);
int controls_listened(void); // 0 = nothing yet, -1 = given up, otherwise the key or button

// The turning since the last call, for the free camera
void controls_take_camera(float *yaw, float *pitch);

#endif
