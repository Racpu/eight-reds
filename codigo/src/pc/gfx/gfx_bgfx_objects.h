// Part of gfx_bgfx.c: the player in the rain, in the snow and after a swim, stars and coins, cannons, and objects that are partly
// see-through. The same as in gfx_metal.m.

enum ObjectKind { OBJECT_BODY, OBJECT_TREASURE, OBJECT_PAINTED, OBJECT_METAL_CAP, OBJECT_VANISH_CAP, OBJECT_PLAIN };

static struct {
    int part;            // enum BodyPart of what is drawn now
    bool fading;         // Between gfx_bgfx_fade_begin and gfx_bgfx_fade_end
    struct Target before, with; // The scene without the object and with it
    uint32_t width, height;     // Of these two. 0 until something fades.
    bgfx_program_handle_t program, fade_program, fade_depth_program;
    bgfx_uniform_handle_t uniform, fade;
} sObjects;

static void init_objects(enum Renderer renderer) {
    sObjects.program = new_program(SHADER(vs_object), SHADER(fs_object));
    sObjects.fade_program = new_program(SHADER(vs_screen), SHADER(fs_fade));
    sObjects.fade_depth_program = new_program(SHADER(vs_screen), SHADER(fs_fade_depth));
    sObjects.uniform = new_uniform("u_object", 4);
    sObjects.fade = new_uniform("u_fade", 1);
    gCanFadeObjects = true;
}

static void gfx_bgfx_set_player(int part) {
    sObjects.part = part;
}

// How the part that is drawn now looks
static enum ObjectKind object_kind(void) {
    const struct SceneEffects *scene = &gSceneEffects;
    const int part = sObjects.part;
    if (part == BODY_PART_NONE || !scene->valid) {
        return OBJECT_PLAIN;
    }
    if (part >= BODY_PART_STAR && part <= BODY_PART_RED_COIN) {
        return OBJECT_TREASURE; // Also on the HUD
    }
    if (!sInScene) {
        return OBJECT_PLAIN;
    }
    if (part == BODY_PART_METAL_MARIO) {
        return OBJECT_METAL_CAP;
    }
    if (part == BODY_PART_VANISH_MARIO) {
        return OBJECT_VANISH_CAP;
    }
    if (part == BODY_PART_PAINTED_METAL) {
        struct HdMaterial *metal = hd_textures_photo("metal");
        return metal != NULL && hd_material_ready(metal) ? OBJECT_PAINTED : OBJECT_PLAIN;
    }
    if (part >= BODY_PART_BODY && part <= BODY_PART_FOOT) {
        return OBJECT_BODY; // Always apply hemisphere indirect lighting + rim + wet/snow/mud
    }
    return OBJECT_PLAIN;
}

static void set_object(enum ObjectKind kind) {
    static const float colors[][2][3] = {
        { { 0.76f, 0.50f, 0.01f }, { 0.96f, 0.76f, 0.05f } }, // Star (rich deep gold)
        { { 0.74f, 0.48f, 0.01f }, { 0.95f, 0.74f, 0.06f } }, // Yellow coin (rich deep gold)
        { { 0.02f, 0.14f, 0.72f }, { 0.14f, 0.46f, 0.95f } }, // Blue coin (deep sapphire blue)
        { { 0.60f, 0.01f, 0.02f }, { 0.90f, 0.08f, 0.06f } }, // Red coin (deep ruby red)
    };
    const struct SceneEffects *scene = &gSceneEffects;
    const int part = sObjects.part;
    float u[4][4] = { { 0 } };

    for (int i = 0; i < 3; i++) {
        u[0][i] = scene->camera[i];
        u[1][i] = scene->day.light_from[i];
    }
    u[0][3] = fmodf(sTime, 600.0f);
    u[1][3] = kind;
    if (kind == OBJECT_BODY) {
        const float reaches = part == BODY_PART_FOOT ? 0.80f : part == BODY_PART_SHIN ? 0.66f : part == BODY_PART_THIGH ? 0.45f : 0.0f;
        u[2][0] = scene->player_wet[0];
        u[2][1] = scene->player_wet[1];
        u[2][2] = scene->player_snow;
        u[2][3] = scene->player[1] - 75.0f;
        u[3][0] = scene->player_water;
        u[3][1] = fmaxf(scene->player_mud[0] * reaches, scene->player_mud[1] * 0.60f);
        u[3][2] = scene->open_sky ? (1.0f - scene->wetness * 0.65f) : 0.30f;
        u[3][3] = scene->day.night;
    } else if (kind == OBJECT_TREASURE) {
        for (int i = 0; i < 2; i++) {
            memcpy(u[2 + i], colors[part - BODY_PART_STAR][i], sizeof(colors[0][0]));
        }
        u[2][3] = part == BODY_PART_STAR ? 0.7f : 0.30f;
        u[3][3] = scene->day.night;
        if (!sInScene) {
            // On the HUD it is always day, and everything is seen from straight ahead
            const float light[3] = { -0.35f, 0.62f, 0.70f };
            for (int i = 0; i < 3; i++) {
                u[0][i] += 1e5f * scene->axes[2][i];
                u[1][i] = light[0] * scene->axes[0][i] + light[1] * scene->axes[1][i] + light[2] * scene->axes[2][i];
            }
            u[3][3] = 0.0f;
        }
    } else if (kind == OBJECT_METAL_CAP) {
        for (int i = 0; i < 3; i++) {
            float sky = scene->day.active ? (0.45f * scene->haze_color[i] + 0.55f * scene->day.top[i]) : scene->haze_color[i];
            u[2][i] = sky;
            u[3][i] = scene->day.active ? scene->day.horizon[i] : scene->haze_color[i];
        }
        u[2][3] = scene->open_sky ? 1.0f : 0.35f;
        u[3][3] = scene->day.night;
    } else if (kind == OBJECT_VANISH_CAP) {
        u[2][0] = 0.70f;
        u[2][1] = 0.90f;
        u[2][2] = 1.00f;
        u[2][3] = scene->day.night;
    } else {
        bgfx_set_texture(2, sMaterialTextures[0], hd_textures_photo("metal")->colors[0]->handle, SMOOTH_FILTER);
    }
    bgfx_set_uniform(sObjects.uniform, u, 4);
}

/* An object that is partly see-through is drawn solid, and then mixed with the scene from before it. That way neither its inside
   nor the order of its layers can be seen. */

static void update_fade_targets(void) {
    if (sObjects.width == sSceneWidth && sObjects.height == sSceneHeight) {
        return;
    }
    if (sObjects.width != 0) {
        bgfx_destroy_frame_buffer(sObjects.before.buffer);
        bgfx_destroy_frame_buffer(sObjects.with.buffer);
    }
    sObjects.width = sSceneWidth;
    sObjects.height = sSceneHeight;
    sObjects.before = new_copy_target();
    sObjects.with = new_copy_target();
}

static void gfx_bgfx_fade_begin(void) {
    if (!sInScene || !gSceneEffects.valid) {
        return;
    }
    update_fade_targets();
    copy_scene_to(&sObjects.before);
    sObjects.fading = true;
}

static void gfx_bgfx_fade_end(float opacity) {
    if (!sObjects.fading) {
        return;
    }
    sObjects.fading = false;
    if (!sInScene) {
        return;
    }
    const float u[4] = { opacity, 0, 0, 0 };
    copy_scene_to(&sObjects.with);
    next_view(sScene.scene.buffer, 0, 0, sSceneWidth, sSceneHeight, BGFX_CLEAR_NONE, 0);
    bgfx_set_uniform(sObjects.fade, u, 1);
    bgfx_set_texture(0, sTexUniforms[0], sObjects.before.color, POINT_FLAGS);
    draw_screen(sObjects.fade_program, BGFX_STATE_WRITE_RGB | BGFX_STATE_MSAA | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA));
    bgfx_set_uniform(sObjects.fade, u, 1);
    bgfx_set_texture(0, sTexUniforms[0], sObjects.before.depth, POINT_FLAGS);
    bgfx_set_texture(1, sTexUniforms[1], sObjects.with.depth, POINT_FLAGS);
    draw_screen(sObjects.fade_depth_program, BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_ALWAYS | BGFX_STATE_MSAA);
}
