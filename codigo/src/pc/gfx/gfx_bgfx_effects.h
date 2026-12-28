// Part of gfx_bgfx.c: what is made from the finished picture of the scene, before it is copied to the window

static struct {
    bgfx_program_handle_t print_program, distances_program, occlusion_program, occlusion_blur_program, bloom_program, blur_program;
    bgfx_uniform_handle_t blur;
    struct Shape box;
} sEffects;

static void init_effects(enum Renderer renderer) {
    static const uint16_t indices[36] = { 0, 1, 2, 2, 1, 3, 4, 6, 5, 5, 6, 7, 0, 4, 1, 1, 4, 5, 2, 3, 6, 6, 3, 7, 0, 2, 4, 4, 2, 6, 1, 5, 3, 3, 5, 7 };
    float corners[8][4];
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 3; j++) {
            corners[i][j] = i & 1 << j ? 1.0f : -1.0f;
        }
        corners[i][3] = 1.0f;
    }
    sEffects.box = new_shape(corners, 8, indices, 36);
    sEffects.print_program = new_program(SHADER(vs_print), SHADER(fs_print));
    sEffects.distances_program = new_program(SHADER(vs_screen), SHADER(fs_distances));
    sEffects.occlusion_program = new_program(SHADER(vs_screen), SHADER(fs_occlusion));
    sEffects.occlusion_blur_program = new_program(SHADER(vs_screen), SHADER(fs_occlusion_blur));
    sEffects.bloom_program = new_program(SHADER(vs_screen), SHADER(fs_bloom));
    sEffects.blur_program = new_program(SHADER(vs_screen), SHADER(fs_blur));
    sEffects.blur = new_uniform("u_blur", 1);
}

// Into a picture of its own, as it can't be drawn on the one that it is made from. Returns whether there is any.
static bool draw_footprints(const struct Target *from) {
    const struct SceneEffects *scene = &gSceneEffects;
    if (!scene->valid || scene->num_prints == 0) {
        return false;
    }
    next_view(sScene.marks.buffer, 0, 0, sScene.width, sScene.height, BGFX_CLEAR_COLOR, 0x808080FF);
    bgfx_touch(sView);
    if (set_copies(&sEffects.box, scene->prints, scene->num_prints, sizeof(struct ScenePrint), 36) > 0) {
        bgfx_set_texture(0, sTexUniforms[0], from->color, POINT_FLAGS);
        bgfx_set_texture(1, sTexUniforms[1], from->depth, POINT_FLAGS);
        // Twice the product. The far sides of the boxes, as the camera can be inside of one.
        bgfx_set_state(BGFX_STATE_WRITE_RGB | BGFX_STATE_CULL_CCW | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_DST_COLOR, BGFX_STATE_BLEND_SRC_COLOR), 0);
        bgfx_submit(sView, sEffects.print_program, 0, BGFX_DISCARD_ALL);
    }
    return true;
}

// A part of the light that is missing in corners. Returns whether there is any.
static bool draw_occlusion(const struct Target *from) {
    const int width = sScene.width / 2, height = sScene.height / 2;
    if (!configAmbientOcclusion || width == 0 || height == 0) {
        return false;
    }
    next_view(sScene.distances.buffer, 0, 0, width, height, BGFX_CLEAR_NONE, 0);
    set_scene_uniforms();
    bgfx_set_texture(0, sTexUniforms[0], from->depth, POINT_FLAGS);
    draw_screen(sEffects.distances_program, WRITE_COLOR);

    next_view(sScene.rough_occlusion.buffer, 0, 0, width, height, BGFX_CLEAR_NONE, 0);
    set_scene_uniforms();
    bgfx_set_texture(0, sTexUniforms[0], from->depth, POINT_FLAGS);
    bgfx_set_texture(1, sTexUniforms[1], sScene.distances.color, POINT_FLAGS);
    draw_screen(sEffects.occlusion_program, WRITE_COLOR);

    next_view(sScene.occlusion.buffer, 0, 0, width, height, BGFX_CLEAR_NONE, 0);
    set_scene_uniforms();
    bgfx_set_texture(0, sTexUniforms[0], sScene.rough_occlusion.color, POINT_FLAGS);
    draw_screen(sEffects.occlusion_blur_program, WRITE_COLOR);
    return true;
}

// Light around what is very bright. Returns whether there is any.
static bool draw_bloom(const struct Target *from) {
    const int width = sScene.width / 4, height = sScene.height / 4;
    if (!configBloom || width == 0 || height == 0) {
        return false;
    }
    next_view(sScene.bloom[0].buffer, 0, 0, width, height, BGFX_CLEAR_NONE, 0);
    set_scene_uniforms();
    bgfx_set_texture(0, sTexUniforms[0], from->color, SCREEN_FLAGS);
    bgfx_set_texture(1, sTexUniforms[1], from->depth, POINT_FLAGS);
    draw_screen(sEffects.bloom_program, WRITE_COLOR);
    for (int i = 0; i < 2; i++) {
        const float u[4] = { i == 0 ? 1.0f / width : 0.0f, i == 0 ? 0.0f : 1.0f / height, width, height };
        next_view(sScene.bloom[1 - i].buffer, 0, 0, width, height, BGFX_CLEAR_NONE, 0);
        bgfx_set_uniform(sEffects.blur, u, 1);
        bgfx_set_texture(0, sTexUniforms[0], sScene.bloom[i].color, SCREEN_FLAGS);
        draw_screen(sEffects.blur_program, WRITE_COLOR);
    }
    return true;
}
