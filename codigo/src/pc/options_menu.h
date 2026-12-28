#ifndef OPTIONS_MENU_H
#define OPTIONS_MENU_H

#include <PR/ultratypes.h>

// Graphics menu, drawn on the darkened pause screen. Opened with R. Returns TRUE while it is open.
s32 options_menu_update_and_render(void);

s32 options_menu_is_open(void);

// Frames per second and so on, on top of everything
void render_performance(void);

// Global hotkeys (F2 Classic/Enhanced toggle) and brief on-screen toast
void options_menu_poll_hotkeys(void);
void options_menu_show_toast(const char *text);

// Whether going to the start menu was chosen, and once the level has faded out
s32 options_menu_wants_title(void);
void start_menu_show_again(void);

// The same settings before the game starts. Returns FALSE once it can start.
s32 start_menu_update_and_render(void);

#endif
