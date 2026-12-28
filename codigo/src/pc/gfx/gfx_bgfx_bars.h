// Part of gfx_bgfx.c: gratings, grilles and chains. The original has flat images with holes. Here each bar is as thick as it is
// wide, and round: a map made from the image says how far each place is from the edge of a bar and how thick the bar is there, and
// fs_bars.sc follows the line of sight through it, between the two sides of a box around each triangle. Like gfx_metal_bars.h.

#define BARS_MAP_SIZE HD_SHAPE_SIZE
#define BARS_PAD 64
#define BARS_THICKEST 0.15f // Half of what is wider than this is as thick as this part of the image

static struct {
    bgfx_program_handle_t program;
    bgfx_uniform_handle_t uniform, map;
} sBars;

static void init_bars(enum Renderer renderer) {
    sBars.program = new_program(SHADER(vs_material), SHADER(fs_bars));
    sBars.uniform = new_uniform("u_bars", 2);
    sBars.map = new_uniform("s_bars", 0);
}

static int smaller_of(int a, int b) {
    return a < b ? a : b;
}
static int larger_of(int a, int b) {
    return a > b ? a : b;
}

static size_t pixels_with_mips(int width, int height) {
    size_t count = 0;
    for (;; width = larger_of(width / 2, 1), height = larger_of(height / 2, 1)) {
        count += (size_t) width * height;
        if (width == 1 && height == 1) {
            return count;
        }
    }
}

// Squared distances to the nearest zero in a row (Felzenszwalb and Huttenlocher)
static void row_distances(float *f, int n, int stride) {
    float g[BARS_MAP_SIZE + 2 * BARS_PAD], z[BARS_MAP_SIZE + 2 * BARS_PAD + 1];
    int v[BARS_MAP_SIZE + 2 * BARS_PAD], k = 0;
    for (int i = 0; i < n; i++) {
        g[i] = f[i * stride];
    }
    v[0] = 0, z[0] = -INFINITY, z[1] = INFINITY;
    for (int q = 1; q < n; q++) {
        float s = ((g[q] + q * q) - (g[v[k]] + v[k] * v[k])) / (2 * q - 2 * v[k]);
        while (s <= z[k]) {
            k--;
            s = ((g[q] + q * q) - (g[v[k]] + v[k] * v[k])) / (2 * q - 2 * v[k]);
        }
        v[++k] = q;
        z[k] = s, z[k + 1] = INFINITY;
    }
    for (int q = 0, j = 0; q < n; q++) {
        while (z[j + 1] < q) {
            j++;
        }
        f[q * stride] = (q - v[j]) * (q - v[j]) + g[v[j]];
    }
}

static int bars_place(int i, int n, int wrap) {
    if (wrap == 2) {
        return i < 0 ? 0 : i >= n ? n - 1 : i;
    }
    int k = ((i % (2 * n)) + 2 * n) % (2 * n);
    return k < n ? k : wrap == 1 ? 2 * n - 1 - k : k - n;
}

// Red: distance to the edge of a bar, negative inside. Green: half of its thickness. Both in pixels of the map.
// The shape is how solid each pixel of the image is.
static bgfx_texture_handle_t make_bars_map(const uint8_t *shape, int w, int h, int wrap_s, int wrap_t, float *thickest) {
    const int W = w + 2 * BARS_PAD, H = h + 2 * BARS_PAD;

    // Continued beyond the borders in the way the image repeats
    float *inside = malloc(W * H * sizeof(float)), *outside = malloc(W * H * sizeof(float)), *thick = calloc(W * H, sizeof(float));
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            bool solid = shape[bars_place(y - BARS_PAD, h, wrap_t) * w + bars_place(x - BARS_PAD, w, wrap_s)] >= 128;
            inside[y * W + x] = solid ? 1e6f : 0.0f;
            outside[y * W + x] = solid ? 0.0f : 1e6f;
        }
    }
    float *both[2] = { inside, outside };
    for (int i = 0; i < 2; i++) {
        for (int x = 0; x < W; x++) {
            row_distances(both[i] + x, H, W);
        }
        for (int y = 0; y < H; y++) {
            row_distances(both[i] + y * W, W, 1);
        }
        for (int k = 0; k < W * H; k++) {
            both[i][k] = fmaxf(sqrtf(both[i][k]) - 0.5f, 0.0f);
        }
    }
    // The radius of a bar is that of the largest circle that fits in it there
    const float limit = BARS_THICKEST * larger_of(w, h);
    for (int y = 1; y < H - 1; y++) {
        for (int x = 1; x < W - 1; x++) {
            const float *p = &inside[y * W + x], d = *p;
            if (d <= 0.0f || (p[1] > d && p[-1] <= d) || (p[-1] > d && p[1] <= d) || (p[W] > d && p[-W] <= d) || (p[-W] > d && p[W] <= d)) {
                continue; // Not in the middle
            }
            float r = fminf(d, limit);
            int reach = (int) ceilf(d);
            for (int j = larger_of(y - reach, 0); j <= smaller_of(y + reach, H - 1); j++) {
                for (int i = larger_of(x - reach, 0); i <= smaller_of(x + reach, W - 1); i++) {
                    if ((i - x) * (i - x) + (j - y) * (j - y) <= (d + 0.5f) * (d + 0.5f)) {
                        thick[j * W + i] = fmaxf(thick[j * W + i], r);
                    }
                }
            }
        }
    }
    const bgfx_memory_t *memory = bgfx_alloc(2 * sizeof(_Float16) * pixels_with_mips(w, h));
    _Float16 *map = (_Float16 *) memory->data;
    *thickest = 1.0f;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            int k = (y + BARS_PAD) * W + x + BARS_PAD;
            float d = 0.0f, r = 0.0f;
            for (int j = -1; j <= 1; j++) {
                for (int i = -1; i <= 1; i++) {
                    d += (outside[k + j * W + i] - inside[k + j * W + i]) / 9.0f;
                    r += thick[k + j * W + i] / 9.0f;
                }
            }
            float in = fminf(fmaxf(-d, 0.0f), r);
            map[2 * (y * w + x)] = d;
            map[2 * (y * w + x) + 1] = sqrtf(fmaxf(in * (2.0f * r - in), 0.0f));
            *thickest = fmaxf(*thickest, map[2 * (y * w + x) + 1]);
        }
    }
    free(inside), free(outside), free(thick);

    // Smaller versions, each right after the one before
    for (int width = w, height = h; width > 1 || height > 1;) {
        const int half_width = larger_of(width / 2, 1), half_height = larger_of(height / 2, 1);
        const int right = width > 1 ? 2 : 0, below = height > 1 ? 2 * width : 0;
        _Float16 *next = map + 2 * width * height;
        for (int y = 0; y < half_height; y++) {
            for (int x = 0; x < half_width; x++) {
                const _Float16 *in = map + 2 * ((height > 1 ? 2 * y : 0) * width + (width > 1 ? 2 * x : 0));
                for (int c = 0; c < 2; c++) {
                    next[2 * (y * half_width + x) + c] = ((float) in[c] + in[c + right] + in[c + below] + in[c + right + below]) / 4.0f;
                }
            }
        }
        map = next, width = half_width, height = half_height;
    }
    return bgfx_create_texture_2d(w, h, w > 1 || h > 1, 1, BGFX_TEXTURE_FORMAT_RG16F, 0, memory, 0);
}

static void cross_product(float out[3], const float a[3], const float b[3]) {
    for (int i = 0; i < 3; i++) {
        const int j = (i + 1) % 3, k = (i + 2) % 3;
        out[i] = a[j] * b[k] - a[k] * b[j];
    }
}
static float length_of(const float v[3]) {
    return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

// What is the same for all triangles
struct BarsPlaces {
    float width, height, thickest, tan, aspect, near, far;
};

// Makes a box around a triangle, as thick as the thickest bar, but only the sides that the line of sight comes in through.
// Returns the number of corners, at most 24.
static int make_box(struct MaterialVertex *out, const float *triangle, size_t num_floats, const struct BarsPlaces *places) {
    const size_t surface = num_floats - SURFACE_FLOATS;
    const float *in[3], *p[3], *uv[3];
    float v[3][3], sides[2][3], seen_sides[2][3], n[3], seen_n[3], across[3], along[3], gu[3], gv[3];
    int count = 0;

    for (int i = 0; i < 3; i++) {
        in[i] = triangle + i * num_floats;
        p[i] = in[i] + surface;
        uv[i] = in[i] + 4;
        v[i][0] = in[i][0] * places->tan * places->aspect; // As seen by the camera
        v[i][1] = in[i][1] * places->tan;
        v[i][2] = in[i][3];
    }
    const float *camera = p[0] + 9, *sun = p[0] + 12;
    for (int i = 0; i < 3; i++) {
        for (int k = 0; k < 2; k++) {
            sides[k][i] = p[k + 1][i] - p[0][i];
            seen_sides[k][i] = v[k + 1][i] - v[0][i];
        }
    }
    cross_product(n, sides[0], sides[1]);
    cross_product(seen_n, seen_sides[0], seen_sides[1]);
    const float area = fmaxf(length_of(n), 0.0001f);
    // The axes of the camera are mirrored
    const float size = -length_of(seen_sides[0]) / fmaxf(length_of(sides[0]), 0.0001f) / fmaxf(length_of(seen_n), 1e-9f);
    for (int i = 0; i < 3; i++) {
        n[i] /= area;
        seen_n[i] *= size;
    }
    cross_product(across, sides[1], n);
    cross_product(along, n, sides[0]);
    for (int i = 0; i < 3; i++) {
        gu[i] = (across[i] * (uv[1][0] - uv[0][0]) + along[i] * (uv[2][0] - uv[0][0])) / area;
        gv[i] = (across[i] * (uv[1][1] - uv[0][1]) + along[i] * (uv[2][1] - uv[0][1])) / area;
    }
    const float scale = fminf(1.0f / fmaxf(length_of(gu) * places->width, 1e-9f), 1.0f / fmaxf(length_of(gv) * places->height, 1e-9f));
    const float thick = fminf(places->thickest * scale, 16.0f);

    for (int k = 0; k < 24; k += k < 6 ? 3 : 6) {
        // Two sides like the triangle, then three between them
        const int corners = k < 6 ? 3 : 6, edge = (k - 6) / 6;
        float out_of[3], from[3];
        if (k < 6) {
            for (int i = 0; i < 3; i++) {
                out_of[i] = k == 0 ? n[i] : -n[i];
                from[i] = camera[i] - p[0][i] - out_of[i] * thick;
            }
        } else {
            float line[3];
            for (int i = 0; i < 3; i++) {
                line[i] = p[(edge + 1) % 3][i] - p[edge][i];
                from[i] = camera[i] - p[edge][i];
            }
            cross_product(out_of, line, n);
        }
        if (out_of[0] * from[0] + out_of[1] * from[1] + out_of[2] * from[2] <= 0.0f) {
            continue;
        }
        for (int q = 0; q < corners; q++) {
            const int corner = k < 6 ? q : q == 1 || q == 4 || q == 5 ? (edge + 1) % 3 : edge;
            const float side = thick * (k < 6 ? (k == 0 ? 1.0f : -1.0f) : q == 2 || q == 3 || q == 5 ? 1.0f : -1.0f);
            struct MaterialVertex *m = &out[count++];
            float at[3];
            memset(m, 0, sizeof(*m));
            read_vertex(in[corner], &m->vertex);
            for (int i = 0; i < 3; i++) {
                m->surface[i] = p[corner][i] + n[i] * side;
                at[i] = v[corner][i] + seen_n[i] * side;
            }
            m->lit = at[2];
            m->vertex.position[0] = at[0] / (places->tan * places->aspect);
            m->vertex.position[1] = at[1] / places->tan;
            const float z = places->far * (at[2] - places->near) / (places->far - places->near);
            m->vertex.position[2] = sHomogeneousDepth ? 2.0f * z - at[2] : z;
            m->vertex.position[3] = at[2];
            // In the order in which main in fs_bars.sc reads them
            const float *values[] = { n, camera, sun, p[0], p[1], p[2], gu };
            for (int i = 0; i < 7; i++) {
                memcpy(&m->of_triangle[3 * i], values[i], 3 * sizeof(float));
            }
            memcpy(m->seams, gv, sizeof(gv));
            m->seams[3] = scale;
            m->unused[0] = thick;
        }
    }
    return count;
}

// Whether the bars of a triangle are close enough for their thickness to be seen
static bool bars_are_near(const float *triangle, size_t num_floats, const struct BarsPlaces *places) {
    const float *uv = triangle + 4, *p = triangle + num_floats - SURFACE_FLOATS, *camera = p + 9;
    float closest = INFINITY, lengths[2], turns = 0.0f;
    for (int k = 0; k < 3; k++) {
        const float *c = p + k * num_floats, d[3] = { c[0] - camera[0], c[1] - camera[1], c[2] - camera[2] };
        closest = fminf(closest, length_of(d));
    }
    for (int k = 0; k < 2; k++) {
        const float *c = p + (k + 1) * num_floats, *t = uv + (k + 1) * num_floats, d[3] = { c[0] - p[0], c[1] - p[1], c[2] - p[2] };
        lengths[k] = length_of(d);
        turns += hypotf(t[0] - uv[0], t[1] - uv[1]);
    }
    const float thick = fminf(2.0f * places->thickest / fmaxf(places->width, places->height) * (lengths[0] + lengths[1]) / fmaxf(turns, 0.001f), 32.0f);
    return thick > 1.5f * 2.0f * places->tan / sScene.height * (closest - fmaxf(lengths[0], lengths[1]) * 0.5f);
}

// Draws the triangles whose bars are solid, and moves the others to the start of the list. Returns how many of those there are.
static size_t draw_bars(float *vertices, size_t num_floats, size_t num_triangles, const struct HdMaterial *material) {
    const struct SceneEffects *scene = &gSceneEffects;
    struct Texture *t = &sTextures[sSelected[0]];
    const struct HdImage *image = t->image;
    static float swapped[3 * 64];

    if (!t->bars || configRelief == 0 || !sDepthTest || material != t->material || image == NULL || image->shape == NULL
        || !hd_image_ready(t->image) || 3 * num_floats > sizeof(swapped) / sizeof(swapped[0])) {
        return num_triangles;
    }
    if (!t->has_bars_map || t->bars_wrap[0] != t->wrap[0] || t->bars_wrap[1] != t->wrap[1]) {
        if (t->has_bars_map) {
            bgfx_destroy_texture(t->bars_map);
        }
        t->bars_map = make_bars_map(image->shape, image->shape_width, image->shape_height, t->wrap[0], t->wrap[1], &t->bars_thickest);
        t->has_bars_map = true;
        memcpy(t->bars_wrap, t->wrap, sizeof(t->wrap));
    }
    const struct BarsPlaces places = { image->shape_width, image->shape_height, t->bars_thickest, scene->tan_half_fov, (float) sScene.width / sScene.height, scene->near, scene->far };

    size_t flat = 0;
    for (size_t i = 0; i < num_triangles; i++) {
        float *triangle = vertices + 3 * i * num_floats, *place = vertices + 3 * flat * num_floats;
        if (!bars_are_near(triangle, num_floats, &places)) {
            if (i != flat) {
                const size_t size = 3 * num_floats * sizeof(float);
                memcpy(swapped, place, size);
                memcpy(place, triangle, size);
                memcpy(triangle, swapped, size);
            }
            flat++;
        }
    }
    const uint32_t most = 24 * (num_triangles - flat);
    if (most == 0 || bgfx_get_avail_transient_vertex_buffer(most, &sMaterialLayout) < most) {
        return num_triangles;
    }
    bgfx_transient_vertex_buffer_t buffer;
    bgfx_alloc_transient_vertex_buffer(&buffer, most, &sMaterialLayout);
    uint32_t count = 0;
    for (size_t i = flat; i < num_triangles; i++) {
        count += make_box((struct MaterialVertex *) buffer.data + count, vertices + 3 * i * num_floats, num_floats, &places);
    }
    if (count > 0) {
        const float u[2][4] = {
            { places.width, places.height, places.thickest, 2.0f * scene->tan_half_fov / sScene.height },
            { scene->near, scene->far, sScene.samples, sDecal ? 2e-6f : 0.0f },
        };
        // The alpha of the shader is how much of the pixel is covered. That of the scene is 0 for casters, and otherwise 1.
        const uint64_t alpha = sScene.caster != 0 ? BGFX_STATE_BLEND_FUNC_SEPARATE(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_ZERO)
            : BGFX_STATE_BLEND_FUNC_SEPARATE(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_INV_DST_ALPHA, BGFX_STATE_BLEND_ONE);
        set_textures();
        set_material(material);
        bgfx_set_uniform(sBars.uniform, u, 2);
        bgfx_set_texture(8, sBars.map, t->bars_map, t->sampler & WRAP_FLAGS);
        bgfx_set_state(WRITE_COLOR | BGFX_STATE_MSAA | BGFX_STATE_DEPTH_TEST_LEQUAL | (sDepthMask ? BGFX_STATE_WRITE_Z : 0) | alpha
                           | (sScene.samples > 1 ? BGFX_STATE_BLEND_ALPHA_TO_COVERAGE : 0), 0);
        bgfx_set_scissor(sDrawScissor[0], sDrawScissor[1], sDrawScissor[2], sDrawScissor[3]);
        bgfx_set_transient_vertex_buffer(0, &buffer, 0, count);
        bgfx_submit(sView, sBars.program, 0, BGFX_DISCARD_ALL);
    }
    return flat;
}
