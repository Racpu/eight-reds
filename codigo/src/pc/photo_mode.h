#ifndef PHOTO_MODE_H
#define PHOTO_MODE_H

#include <stdbool.h>
#include <stddef.h>
#include <PR/ultratypes.h>

// Free-camera Photo Mode (F3 or Pause menu -> Photo mode)
bool photo_mode_active(void);
void photo_mode_request_from_menu(void);
bool photo_mode_consume_menu_request(void);
void photo_mode_update(void);
void photo_mode_apply_camera(Vec3f pos, Vec3f focus);
f32 photo_mode_fov(void);
bool photo_mode_take_screenshot(char *path, size_t size);

#endif
