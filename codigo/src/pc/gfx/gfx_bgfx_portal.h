// Part of gfx_bgfx.c: 3D parallax doorway portal at Peach's Castle main entrance (both entering and exiting).
// Draws a recessed 5-face portal box behind the open double doors using real 3D ray-plane depth intersection,
// showing a procedural 3D architectural diorama immediately and upgrading to a live GPU capture of the opposite side.

#define PORTAL_WIDTH 1024
#define PORTAL_HEIGHT 576

struct PortalCapture {
    struct Target target;
    bool valid;
    float best_score;
    float pos[3];
    float axis_x[3], axis_y[3], axis_z[3];
    float tan_half_fov, aspect;
    float day_light[3];
};

static struct {
    bgfx_program_handle_t program;
    bgfx_uniform_handle_t uniform, texture;
    bgfx_vertex_layout_t layout;
    struct PortalCapture inside;  // Captured in LEVEL_CASTLE area 1, shown when entering from castle_grounds
    struct PortalCapture outside; // Captured in LEVEL_CASTLE_GROUNDS area 1, shown when exiting castle_inside
    float outdoor_night;
    float outdoor_rain;
    float outdoor_sky_top[3];
    char last_pack[TEXTURE_PACK_NAME_SIZE];
} sPortal;

static void init_portal(enum Renderer renderer) {
    bgfx_vertex_layout_begin(&sPortal.layout, bgfx_get_renderer_type());
    bgfx_vertex_layout_add(&sPortal.layout, BGFX_ATTRIB_POSITION, 3, BGFX_ATTRIB_TYPE_FLOAT, false, false);
    bgfx_vertex_layout_end(&sPortal.layout);

    sPortal.program = (bgfx_program_handle_t) BGFX_INVALID_HANDLE;
#if defined(__APPLE__)
    sPortal.program = new_program(SHADER(vs_portal), SHADER(fs_portal));
#elif defined(__linux__)
    sPortal.program = new_program(SHADER(vs_portal), SHADER(fs_portal));
#else
    if (sRenderers[renderer].type == BGFX_RENDERER_TYPE_VULKAN) {
        sPortal.program = new_program(bgfx_copy(vs_portal_spv, sizeof(vs_portal_spv)), bgfx_copy(fs_portal_spv, sizeof(fs_portal_spv)));
    } else if (sRenderers[renderer].type == BGFX_RENDERER_TYPE_OPENGL) {
        sPortal.program = new_program(bgfx_copy(vs_portal_glsl, sizeof(vs_portal_glsl)), bgfx_copy(fs_portal_glsl, sizeof(fs_portal_glsl)));
    }
#endif
    sPortal.uniform = new_uniform("u_portal", 7);
    sPortal.texture = new_uniform("s_portal", 0);
    sPortal.inside.target = new_screen_target(PORTAL_WIDTH, PORTAL_HEIGHT, BGFX_TEXTURE_FORMAT_RGBA8, SCREEN_FLAGS);
    sPortal.outside.target = new_screen_target(PORTAL_WIDTH, PORTAL_HEIGHT, BGFX_TEXTURE_FORMAT_RGBA8, SCREEN_FLAGS);
    sPortal.inside.best_score = -100.0f;
    sPortal.outside.best_score = -100.0f;
    sPortal.outdoor_sky_top[0] = 0.20f;
    sPortal.outdoor_sky_top[1] = 0.54f;
    sPortal.outdoor_sky_top[2] = 0.94f;
}

static void portal_emit_quad(float **dst, const float a[3], const float b[3], const float c[3], const float d[3]) {
    const float *verts[6] = { a, b, c, a, c, d };
    for (int i = 0; i < 6; i++) {
        memcpy(*dst, verts[i], 3 * sizeof(float));
        *dst += 3;
    }
}

static void draw_castle_portal(void) {
    const struct SceneEffects *scene = &gSceneEffects;
    if (!scene->valid || scene->castle_portal == 0 || !BGFX_HANDLE_IS_VALID(sPortal.program)) {
        return;
    }
    if (strcmp(sPortal.last_pack, configTexturePack) != 0) {
        snprintf(sPortal.last_pack, sizeof(sPortal.last_pack), "%s", configTexturePack);
        sPortal.inside.valid = false;
        sPortal.outside.valid = false;
        sPortal.inside.best_score = -100.0f;
        sPortal.outside.best_score = -100.0f;
    }

    const bool entering = scene->castle_portal == 1;
    if (entering) {
        sPortal.outdoor_night = scene->day.night;
        sPortal.outdoor_rain = scene->wetness;
        if (scene->day.active) {
            memcpy(sPortal.outdoor_sky_top, scene->day.top, sizeof(sPortal.outdoor_sky_top));
        }
        // Only draw when camera is in front of and reasonably near Peach's Castle main entrance
        if (scene->camera[2] <= -3380.0f || scene->camera[2] > 600.0f || fabsf(scene->camera[0]) > 2400.0f) {
            return;
        }
    } else {
        // Inside Peach's Castle main hall looking toward the exit door at (-1023, 0, 2202)
        if (scene->camera[2] >= 2380.0f || scene->camera[2] < -600.0f || fabsf(scene->camera[0] + 1023.0f) > 2400.0f) {
            return;
        }
    }

    // 5-face recessed hollow portal box tucked cleanly behind the closed wooden doors and stone jambs,
    // deep enough that the swinging double doors and Mario walking through stay fully in front of the portal walls.
    float x0, x1, y0, y1, z0, z1;
    float door_pos[3];
    if (entering) {
        door_pos[0] = 0.0f;
        door_pos[1] = 803.0f;
        door_pos[2] = -3155.0f;
        x0 = -168.0f;
        x1 = 169.0f;
        y0 = 794.0f;
        y1 = 1070.0f;
        z0 = -3206.0f;
        z1 = -3520.0f;
    } else {
        door_pos[0] = -1023.0f;
        door_pos[1] = 0.0f;
        door_pos[2] = 2202.0f;
        x0 = -1194.0f;
        x1 = -852.0f;
        y0 = -12.0f;
        y1 = 272.0f;
        z0 = 2220.0f;
        z1 = 2540.0f;
    }

    const float fbl[3] = { x0, y0, z0 }, fbr[3] = { x1, y0, z0 }, ftr[3] = { x1, y1, z0 }, ftl[3] = { x0, y1, z0 };
    const float bbl[3] = { x0, y0, z1 }, bbr[3] = { x1, y0, z1 }, btr[3] = { x1, y1, z1 }, btl[3] = { x0, y1, z1 };

    bgfx_transient_vertex_buffer_t vb;
    if (bgfx_get_avail_transient_vertex_buffer(30, &sPortal.layout) < 30) {
        return;
    }
    bgfx_alloc_transient_vertex_buffer(&vb, 30, &sPortal.layout);
    float *dst = (float *) vb.data;
    portal_emit_quad(&dst, bbl, bbr, btr, btl); // Back wall
    portal_emit_quad(&dst, fbl, bbl, btl, ftl); // Left side
    portal_emit_quad(&dst, bbr, fbr, ftr, btr); // Right side
    portal_emit_quad(&dst, ftl, btl, btr, ftr); // Top
    portal_emit_quad(&dst, fbl, fbr, bbr, bbl); // Bottom

    const struct PortalCapture *cap = entering ? &sPortal.inside : &sPortal.outside;
    float u[7][4] = { { 0 } };
    u[0][0] = door_pos[0];
    u[0][1] = door_pos[1];
    u[0][2] = door_pos[2];
    u[0][3] = (float) scene->castle_portal;
    if (cap->valid) {
        memcpy(u[1], cap->pos, 3 * sizeof(float));
        u[1][3] = 1.0f;
        memcpy(u[2], cap->axis_x, 3 * sizeof(float));
        u[2][3] = cap->tan_half_fov;
        memcpy(u[3], cap->axis_y, 3 * sizeof(float));
        u[3][3] = cap->aspect;
        memcpy(u[4], cap->axis_z, 3 * sizeof(float));
        memcpy(u[5], cap->day_light, 3 * sizeof(float));
    } else {
        u[2][3] = 1.0f;
        u[3][3] = 1.0f;
        u[5][0] = u[5][1] = u[5][2] = 1.0f;
    }
    u[4][3] = sPortal.outdoor_night;
    u[5][3] = sPortal.outdoor_rain;
    memcpy(u[6], sPortal.outdoor_sky_top, 3 * sizeof(float));
    u[6][3] = 1.0f;

    set_scene_uniforms();
    bgfx_set_uniform(sPortal.uniform, u, 7);
    bgfx_set_texture(0, sPortal.texture, cap->valid ? cap->target.color : sTextures[0].handle, SCREEN_FLAGS);
    bgfx_set_state(WRITE_COLOR | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_MSAA, 0);
    bgfx_set_transient_vertex_buffer(0, &vb, 0, 30);
    bgfx_submit(sView, sPortal.program, 0, BGFX_DISCARD_ALL);
}

// Automatically captures a real GPU view of the castle hall / outside grounds whenever the camera looks straight away from the doorway
static void capture_castle_portal(const struct Target *from) {
    const struct SceneEffects *scene = &gSceneEffects;
    if (!scene->valid || scene->castle_portal == 0 || scene->underwater || !BGFX_HANDLE_IS_VALID(sPortal.program)) {
        return;
    }
    // World-space camera forward vector (matches from_view(0, 0, 1) - CAMERA in scene.sh)
    const float fwd[3] = { -scene->axes[0][2], -scene->axes[1][2], -scene->axes[2][2] };
    const float *cam = scene->camera;

    struct PortalCapture *slot = NULL;
    float score = -100.0f;
    if (scene->castle_portal == 2) {
        // Inside Peach's Castle main hall looking straight into the lobby (-Z), including spawn camera behind door
        if (fabsf(cam[0] + 1023.0f) < 620.0f && cam[2] > 900.0f && cam[2] < 2750.0f && cam[1] > 60.0f && cam[1] < 640.0f && fwd[2] < -0.58f) {
            slot = &sPortal.inside;
            score = -fwd[2] - 0.00040f * fabsf(cam[0] + 1023.0f) - 0.00022f * fabsf(cam[2] - 2100.0f) - 0.00050f * fabsf(cam[1] - 240.0f);
        }
    } else if (scene->castle_portal == 1) {
        // Outside Peach's Castle looking straight out across the stone porch & arched stone bridge (+Z)
        if (fabsf(cam[0]) < 620.0f && cam[2] > -3500.0f && cam[2] < -1100.0f && cam[1] > 830.0f && cam[1] < 1460.0f && fwd[2] > 0.58f) {
            slot = &sPortal.outside;
            score = fwd[2] - 0.00040f * fabsf(cam[0]) - 0.00022f * fabsf(cam[2] + 3050.0f) - 0.00050f * fabsf(cam[1] - 1020.0f);
        }
    }
    if (slot == NULL) {
        return;
    }
    // Prefer captures where Mario isn't filling the immediate center of the lens
    float mdx = scene->player[0] - cam[0], mdy = scene->player[1] - cam[1], mdz = scene->player[2] - cam[2];
    float mdist = sqrtf(mdx * mdx + mdy * mdy + mdz * mdz);
    if (mdist < 260.0f) {
        score -= 0.25f * (1.0f - mdist / 260.0f);
    }
    if (slot->valid && score <= slot->best_score + 0.04f) {
        return;
    }

    static const float color_copy[4] = { 0, 0, 0, 5 }, zero[4] = { 0 };
    const float corners[3][2] = { { -1.0f, -1.0f }, { 3.0f, -1.0f }, { -1.0f, 3.0f } };
    const bool bottom_left = bgfx_get_caps()->originBottomLeft;
    bgfx_transient_vertex_buffer_t quad;
    if (bgfx_get_avail_transient_vertex_buffer(3, &sLayout) < 3) {
        return;
    }
    next_view(slot->target.buffer, 0, 0, PORTAL_WIDTH, PORTAL_HEIGHT, BGFX_CLEAR_NONE, 0);
    bgfx_alloc_transient_vertex_buffer(&quad, 3, &sLayout);
    for (int i = 0; i < 3; i++) {
        struct Vertex *v = (struct Vertex *) (quad.data + i * sizeof(struct Vertex));
        memset(v, 0, sizeof(*v));
        v->position[0] = corners[i][0];
        v->position[1] = corners[i][1];
        v->position[3] = 1.0f;
        v->tex[0] = corners[i][0] * 0.5f + 0.5f;
        v->tex[1] = bottom_left ? (corners[i][1] * 0.5f + 0.5f) : (0.5f - corners[i][1] * 0.5f);
    }
    bgfx_set_texture(0, sTexUniforms[0], from->color, SCREEN_FLAGS);
    bgfx_set_texture(1, sTexUniforms[1], sTextures[0].handle, 0);
    bgfx_set_uniform(sColorUniform, color_copy, 1);
    bgfx_set_uniform(sAlphaUniform, zero, 1);
    bgfx_set_uniform(sOptionsUniform, zero, 1);
    bgfx_set_uniform(sFrameUniform, zero, 1);
    bgfx_set_state(WRITE_COLOR, 0);
    bgfx_set_transient_vertex_buffer(0, &quad, 0, 3);
    bgfx_submit(sView, sGameProgram, 0, BGFX_DISCARD_ALL);

    memcpy(slot->pos, cam, sizeof(slot->pos));
    for (int j = 0; j < 3; j++) {
        slot->axis_x[j] = j == 2 ? -scene->axes[0][j] : scene->axes[0][j];
        slot->axis_y[j] = j == 2 ? -scene->axes[1][j] : scene->axes[1][j];
        slot->axis_z[j] = j == 2 ? -scene->axes[2][j] : scene->axes[2][j];
        slot->day_light[j] = scene->day.light[j];
    }
    slot->tan_half_fov = scene->tan_half_fov;
    slot->aspect = (float) sSceneWidth / (float) (sSceneHeight > 0 ? sSceneHeight : 1);
    slot->best_score = score;
    slot->valid = true;
}
