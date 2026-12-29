// Makes a texture pack for the port from photographs, following a recipe such as tools/realista.txt
// usage: make_texture_pack RECIPE PHOTO_DIR OUTPUT_DIR [IMAGE_DIR]   (run in the root of the repository)
// Compile with -O2 -pthread -lm
//
// IMAGE_DIR has larger versions of the original images, with the same paths. Those that no photo replaces are
// copied to the pack, and skies are cut into tiles.
//
// photo NAME MAPPING SIZE DEPTH R G B [FILE [LAYOUT [ROUND GLOSS]]]   describes a photo (FILE when its name is another one).
//   With the layout blocks, a wall is built from it like that of the castle: an image is two by two repetitions of the
//   original. Any other word keeps it as it is.
//   Instead of a file, =metal (not colors, but how light, rusty and rough it is), =marble, =fluted (marble with grooves),
//   =wood, =door (as large as a door), =ice, =carpet, =tiles, =plaster, =darkwood, =brass, =basalt, =wetstone and =canvas are drawn.
//   If NAME_rough.jpg is present next to a photo, its per-pixel roughness modulates relief cavity and gloss response.
//   ROUND: how far from an edge the surface bends towards the next one. GLOSS: how much light it reflects, 0 to 1.
//   MAPPING: natural (projected from all sides, for terrain), masonry (upright on walls) or uv (like the original)
//   SIZE:    of the photo in the world. The player is 160 tall. Not used with uv.
//   DEPTH:   of the relief as a part of the size
//   R G B:   what is high, when there is no height map NAME_disp.jpg next to the photo
// TEXTURE MODE PHOTO TINT [PHOTO2]      describes what replaces a texture:
//   replace: the photo, with its color moved towards the original by TINT
//   detail:  the original colors with the surface of the photo
//   grass:   PHOTO where the original is green, PHOTO2 elsewhere
// TEXTURE grain STRENGTH                adds the grain of wood to the orange places of the image from IMAGE_DIR
// TEXTURE smooth RADIUS                 the original image, enlarged, when that from IMAGE_DIR has other colors
// TEXTURE cloud RADIUS                  the cloud of the original with finer edges, and nothing around it
// TEXTURE glyph line|=|star|coin        a letter of the small font: the original drawn with lines, or with its pixels rounded
// TEXTURE railing PHOTO TINT PHOTO2     the solid shape of a railing: PHOTO on the handrail, PHOTO2 on the posts
// TEXTURE#relva MODE ...                the same, for what is under the grass or flowers that grow on a texture
// TEXTURE strokes WIDTH X,Y ... / X,Y ...  draws lines through these places of the original, for handwriting
// TEXTURE own DEPTH [on PHOTO AMOUNT] [draw box] [glow] [metal SHINE RUST [cool]]
//                                       gives the image from IMAGE_DIR (or the original, enlarged) a relief of its own
//   on:    with the grain of a photo, as if painted on it
//   draw box: a side of the metal box instead: a riveted red frame around a steel plate
//   glow:  boosts bright warm molten/emissive pixels so bloom wraps them naturally
//   metal: reflects its surroundings, and has scratches and rust from the photo called metal. With cool only where the
//          image is grey, green or blue, for metal parts on wood.
//
// Images of replacement models are called modelos/NAME, and are looked for in IMAGE_DIR.
//
// The output is materiais.txt and for each photo its colors and its relief (normal, height and hollows).
#include <dirent.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <unistd.h>
#endif

#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb/stb_image_write.h"

#define COLOR_SIZE 2048
#define RELIEF_SIZE 1024
#define OWN_SIZE 512
#define OWN_MAX_SIZE 1024
#define MAX_FIELDS 512
#define MAX_PATH_SIZE 1024
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

struct Line {
    int count;
    char **f;
};
struct Lines {
    int count;
    struct Line *line;
};
struct Path {
    char s[MAX_PATH_SIZE];
};

static struct Path path_of(const char *format, const char *a, const char *b, const char *c) {
    struct Path p;
    if (snprintf(p.s, sizeof(p.s), format, a, b, c) >= (int) sizeof(p.s)) {
        fprintf(stderr, "path too long\n");
        exit(1);
    }
    return p;
}

/* Work on all processors. Each number from 0 to count is done once. */

struct Work {
    void (*work)(int i, void *data);
    void *data;
    int count;
    atomic_int next;
};

static void *worker(void *argument) {
    struct Work *w = argument;
    for (int i; (i = atomic_fetch_add(&w->next, 1)) < w->count;) w->work(i, w->data);
    return NULL;
}

static void in_parallel(int count, void (*work)(int i, void *data), void *data) {
    pthread_t threads[64];
    struct Work w = { work, data, count, 0 };
#ifdef _WIN32
    const char *number = getenv("NUMBER_OF_PROCESSORS");
    const int cpus = number != NULL ? atoi(number) : 4;
#else
    const long online = sysconf(_SC_NPROCESSORS_ONLN);
    const int cpus = online > 0 ? (int) online : 4;
#endif
    const int wanted = MIN(MIN(MAX(cpus, 1), 64), count);
    int started = 0;
    while (started < wanted && pthread_create(&threads[started], NULL, worker, &w) == 0) started++;
    worker(&w);
    for (int i = 0; i < started; i++) pthread_join(threads[i], NULL);
}

static void make_folder(const char *path) {
#ifdef _WIN32
    _mkdir(path);
#else
    mkdir(path, 0755);
#endif
}

// All of them, up to the last slash
static void make_folders(const char *path) {
    struct Path p = path_of("%s", path, "", "");
    for (char *s = p.s + 1; *s != '\0'; s++) {
        if (*s == '/') {
            *s = '\0';
            make_folder(p.s);
            *s = '/';
        }
    }
}

static bool exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

static float cubic(float x) {
    x = fabsf(x);
    return x < 1 ? (1.5f * x - 2.5f) * x * x + 1 : x < 2 ? ((-0.5f * x + 2.5f) * x - 4) * x + 2 : 0;
}

// Changes the number of columns, and swaps rows and columns. Straight up to 0 to 1 at the end.
static float *resized(const float *src, int w, int h, int to) {
    float *out = malloc((size_t) to * h * 4 * sizeof(float));
    const float step = (float) w / to, wide = fmaxf(step, 1);
    for (int x = 0; x < to; x++) {
        const float middle = (x + 0.5f) * step - 0.5f;
        const int first = (int) ceilf(middle - 2 * wide), last = (int) floorf(middle + 2 * wide);
        for (int y = 0; y < h; y++) {
            float sum[4] = { 0 }, weight = 0;
            for (int i = first; i <= last; i++) {
                const float k = cubic((i - middle) / wide), *p = &src[4 * ((size_t) y * w + MIN(MAX(i, 0), w - 1))];
                for (int c = 0; c < 4; c++) sum[c] += k * p[c];
                weight += k;
            }
            for (int c = 0; c < 4; c++) out[4 * ((size_t) x * h + y) + c] = fminf(1, fmaxf(0, sum[c] / weight));
        }
    }
    return out;
}

static float *load(const char *path, int *w, int *h, bool required) { // Straight RGBA, 0 to 1
    int width, height, channels;
    uint8_t *buf = stbi_load(path, &width, &height, &channels, 4);
    if (buf == NULL) {
        if (!required) return NULL;
        fprintf(stderr, "can't read %s\n", path);
        exit(1);
    }
    if (*w == 0) *w = width, *h = height;
    // Resized with the color multiplied by the alpha
    float *px = malloc((size_t) width * height * 4 * sizeof(float));
    for (size_t i = 0; i < (size_t) width * height; i++) {
        const float a = buf[4 * i + 3] / 255.0f;
        for (int k = 0; k < 3; k++) px[4 * i + k] = buf[4 * i + k] / 255.0f * a;
        px[4 * i + 3] = a;
    }
    stbi_image_free(buf);
    if (*w != width || *h != height) {
        float *turned = resized(px, width, height, *w), *done = resized(turned, height, *w, *h);
        free(px), free(turned);
        px = done;
    }
    for (size_t i = 0; i < (size_t) *w * *h; i++) {
        float *p = &px[4 * i];
        if (p[3] < 0.5f / 255) p[3] = 0;
        for (int k = 0; k < 3; k++) p[k] = p[3] > 0 ? fminf(p[k] / p[3], 1) : 0;
    }
    return px;
}

static void save_sizes(const char *path, const uint8_t *rgba, int w, int h, bool png) {
    make_folders(path);
    // Above 90 each pixel keeps its own color
    if (!(png ? stbi_write_png(path, w, h, 4, rgba, 4 * w) : stbi_write_jpg(path, w, h, 4, rgba, 91))) {
        fprintf(stderr, "can't write %s\n", path);
        exit(1);
    }
}
static void save(const char *path, const uint8_t *rgba, int size, bool png) {
    save_sizes(path, rgba, size, size, png);
}

// Three box blurs of one channel, wrapping around
static float *blurred(const float *src, int size, int r) {
    float *a = malloc((size_t) size * size * sizeof(float)), *b = malloc((size_t) size * size * sizeof(float));
    memcpy(a, src, (size_t) size * size * sizeof(float));
    for (int pass = 0; pass < 6; pass++) {
        // Each pass blurs the rows and transposes
        for (int y = 0; y < size; y++) {
            const float *row = &a[y * size];
            double sum = 0;
            for (int i = -r; i <= r; i++) sum += row[(i + size) % size];
            for (int x = 0; x < size; x++) {
                b[x * size + y] = sum / (2 * r + 1);
                sum += row[(x + r + 1) % size] - row[(x - r + size) % size];
            }
        }
        float *t = a;
        a = b, b = t;
    }
    free(b);
    return a;
}

// Scales to between 0 and 1. The highest and lowest places are compressed, not cut off.
static void normalize_range(float *v, size_t n) {
    double mean = 0, var = 0;
    for (size_t i = 0; i < n; i++) mean += v[i];
    mean /= n;
    for (size_t i = 0; i < n; i++) var += (v[i] - mean) * (v[i] - mean);
    double dev = sqrt(var / n) + 1e-6;
    for (size_t i = 0; i < n; i++) v[i] = 0.5 + 0.5 * tanh((v[i] - mean) / dev * 0.5);
}

// Normal, height and hollows (optionally modulated by per-pixel roughness: 0 = smooth/glossy, 1 = matte/rough) as RGBA
static void write_relief_rough(const float *shape, const float *around, const float *rough, int w, float depth, uint8_t *bytes) {
    int h = w;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            size_t i = (size_t) y * w + x;
            float dx = shape[y * w + (x + 1) % w] - shape[y * w + (x + w - 1) % w];
            float dy = shape[(y + 1) % h * w + x] - shape[(y + h - 1) % h * w + x];
            float nx = -dx * 0.5f * w * depth, ny = -dy * 0.5f * h * depth;
            float len = sqrtf(nx * nx + ny * ny + 1);
            float hollow = fminf(1, fmaxf(0, 1 + 2.2f * (shape[i] - around[i])));
            if (rough != NULL) {
                float smoothness = 1.0f - fminf(1.0f, fmaxf(0.0f, rough[i]));
                hollow = fminf(1.0f, fmaxf(0.0f, hollow * (0.72f + 0.34f * smoothness)));
            }
            // Alpha stays above 0, or the color channels would be lost
            float v[4] = { nx / len * 0.5f + 0.5f, ny / len * 0.5f + 0.5f, shape[i], 0.2f + 0.8f * hollow };
            for (int k = 0; k < 4; k++) bytes[4 * i + k] = fminf(1, fmaxf(0, v[k])) * 255 + 0.5f;
        }
    }
}

static void write_relief(const float *shape, const float *around, int w, float depth, uint8_t *bytes) {
    write_relief_rough(shape, around, NULL, w, depth, bytes);
}

// Turns a photo of rock into a wall of large blocks. The height is only for the relief.
static void build_blocks(float *px, float *height, int w) {
    size_t n = (size_t) w * w;
    double mean = 0, mean_height = 0;
    for (size_t i = 0; i < n; i++) {
        mean += 0.3f * px[4 * i] + 0.59f * px[4 * i + 1] + 0.11f * px[4 * i + 2];
        if (height != NULL) mean_height += height[i];
    }
    mean /= n, mean_height /= n;
    for (int y = 0; y < w; y++) {
        for (int x = 0; x < w; x++) {
            size_t i = (size_t) y * w + x;
            float v = 4.0f * y / w, u = 4.0f * x / w + ((int) v % 2 == 0 ? 0.53f : 0.0f);
            int row = v, column = (int) u % 4;
            float fx = u - (int) u, fy = v - row;
            // Slightly uneven edges with round corners
            float rough = height != NULL ? (height[i] - mean_height) * 0.02f : 0;
            float ex = fminf(fx, 1 - fx) + rough, ey = fminf(fy, 1 - fy) + rough, round = 0.05f;
            float cx = fmaxf(0, round - ex), cy = fmaxf(0, round - ey);
            float inside = ex < round && ey < round ? round - sqrtf(cx * cx + cy * cy) : fminf(ex, ey);
            float k = fminf(1, fmaxf(0, (inside - 0.008f) / 0.035f));
            k = k * k * (3 - 2 * k);
            float shade = 0.93f + 0.14f * fmodf(row * 0.618f + column * 0.381f + row * column * 0.27f, 1);
            float light = 0.3f * px[4 * i] + 0.59f * px[4 * i + 1] + 0.11f * px[4 * i + 2];
            for (int c = 0; c < 3; c++) {
                // Mostly grey, with a little of the color of the photo
                float rock = 0.75f * light + 0.25f * px[4 * i + c];
                px[4 * i + c] = fminf(1, 0.72f * shade * powf(rock / mean, 0.45f) * (0.7f + 0.3f * k));
            }
            if (height != NULL) height[i] = 0.12f + 0.68f * k + 0.35f * (height[i] - mean_height);
        }
    }
}

/* Drawn materials. All repeat after 1 in both directions, except the door. */

static float lattice(int x, int y, int px, int py, uint32_t seed) {
    uint32_t v = (uint32_t) ((x % px + px) % px) * 0x9E3779B1u ^ (uint32_t) ((y % py + py) % py) * 0x85EBCA77u ^ seed * 0xC2B2AE3Du;
    v ^= v >> 15, v *= 0x2C1B3C6D, v ^= v >> 12, v *= 0x297A2D39, v ^= v >> 15;
    return (v & 0xFFFFFF) / 16777215.0f;
}

static float value_noise(float u, float v, int px, int py, uint32_t seed) {
    float x = u * px, y = v * py;
    int ix = floorf(x), iy = floorf(y);
    float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
    float a = lattice(ix, iy, px, py, seed), b = lattice(ix + 1, iy, px, py, seed);
    float c = lattice(ix, iy + 1, px, py, seed), d = lattice(ix + 1, iy + 1, px, py, seed);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}

static float layered_noise(float u, float v, int px, int py, int layers, uint32_t seed) {
    float sum = 0, weight = 0, w = 1;
    for (int i = 0; i < layers; i++, w *= 0.5f) {
        sum += w * value_noise(u, v, px << i, py << i, seed + i);
        weight += w;
    }
    return sum / weight;
}

static float smooth_between(float a, float b, float x) {
    x = fminf(1, fmaxf(0, (x - a) / (b - a)));
    return x * x * (3 - 2 * x);
}

static void marble_at(float u, float v, float *rgb) {
    float a = layered_noise(u, v, 4, 4, 5, 11) - 0.5f, b = layered_noise(u, v, 4, 4, 5, 23) - 0.5f;
    float wide = expf(-fabsf(layered_noise(u + 0.22f * a, v + 0.22f * b, 3, 3, 4, 37) - 0.5f) * 34);
    float thin = expf(-fabsf(layered_noise(u - 0.12f * b, v + 0.12f * a, 7, 7, 4, 53) - 0.5f) * 46);
    float cloud = layered_noise(u + 0.1f * b, v, 3, 3, 5, 71), some = smooth_between(0.4f, 0.65f, layered_noise(u, v, 3, 3, 2, 89));
    float light = 0.96f - 0.26f * (1 - cloud) - 0.34f * wide * some - 0.14f * thin;
    rgb[0] = light * 0.985f, rgb[1] = light * 0.985f, rgb[2] = light;
}

// The grain runs along v. The rings of the tree are cut around x = middle.
static float wood_at(float u, float v, float middle, uint32_t seed, float *rgb) {
    float warp = layered_noise(u, v, 6, 2, 3, seed);
    float d = hypotf(u - middle, (v - 0.37f) * 0.09f);
    float rings = 0.5f + 0.5f * sinf(6.2832f * (d * 24 + warp * 2.6f));
    float fiber = layered_noise(u, v, 300, 7, 2, seed + 5), pores = smooth_between(0.66f, 0.8f, value_noise(u, v, 512, 26, seed + 9));
    float dark = 0.36f * rings * (0.6f + 0.4f * fiber) + 0.34f * fiber + 0.2f * layered_noise(u, v, 3, 1, 2, seed + 13);
    dark = fminf(1, smooth_between(0.1f, 0.85f, dark) + 0.22f * pores);
    const float light_wood[3] = { 0.86f, 0.52f, 0.26f }, dark_wood[3] = { 0.56f, 0.27f, 0.10f };
    for (int k = 0; k < 3; k++) rgb[k] = light_wood[k] + (dark_wood[k] - light_wood[k]) * dark;
    return 0.6f - 0.22f * dark;
}

// Upright boards on both sides, three boards across and two panels, where the HD model of the door has them
static float door_at(float u, float v, float *rgb) {
    float x = 1040 * (u < 0.5f ? u : 1 - u), y = 1040 * (1 - v), height;
    int part = x < 84 || x > 466 ? 0 : y > 933 ? 1 : y < 96 ? 2 : y > 366 && y < 497 ? 3 : y > 500 ? 4 : 5;
    float shade = (float[]) { 1.0f, 0.95f, 0.92f, 0.97f, 1.07f, 1.04f }[part], joint = 1;
    if (part >= 1 && part <= 3) {
        height = wood_at(y / 1040 + part * 0.31f, x / 1040, (part == 1 ? 1.02f : part == 2 ? 0.02f : 0.43f) + part * 0.31f, 200 + part * 17, rgb);
        joint = fminf(fabsf(x - 84), fabsf(x - 466));
    } else if (part == 0) {
        height = wood_at(u + (x > 300 ? 0.23f : 0), v, x > 300 ? 0.79f : -0.03f, x > 300 ? 141 : 101, rgb);
        joint = fminf(fabsf(x - 84), fabsf(x - 466));
        if ((y > 100 && y < 366) || (y > 497 && y < 933)) joint = 100;
    } else {
        height = wood_at(x / 1040, v, 0.265f, 300 + part * 29, rgb);
        joint = 100;
    }
    float gap = smooth_between(0.4f, 2.6f, joint);
    for (int k = 0; k < 3; k++) rgb[k] = fminf(1, rgb[k] * shade * (0.45f + 0.55f * gap));
    return height * (0.4f + 0.6f * gap);
}

// Scratches in all directions, as height to take away
#define SCRATCHES 90
static struct Scratch {
    float length, x, y, cos, sin, bend, width, depth;
} sScratches[SCRATCHES];

static void prepare_scratches(uint32_t seed) {
    for (int i = 0; i < SCRATCHES; i++) {
        const float angle = 6.2832f * lattice(i, 1, 4096, 8, seed);
        sScratches[i] = (struct Scratch) { 0.03f + 0.16f * powf(lattice(i, 2, 4096, 8, seed), 3), lattice(i, 3, 4096, 8, seed), lattice(i, 4, 4096, 8, seed),
            cosf(angle), sinf(angle), lattice(i, 5, 4096, 8, seed) - 0.5f, 0.0005f + 0.0008f * lattice(i, 6, 4096, 8, seed),
            0.35f + 0.65f * lattice(i, 7, 4096, 8, seed) };
    }
}

static float scratches_at(float u, float v) {
    float deepest = 0;
    for (int i = 0; i < SCRATCHES; i++) {
        const struct Scratch *s = &sScratches[i];
        float dx = u - s->x, dy = v - s->y;
        dx -= dx > 0.5f ? 1 : dx < -0.5f ? -1 : 0, dy -= dy > 0.5f ? 1 : dy < -0.5f ? -1 : 0;
        const float along = dx * s->cos + dy * s->sin, across = fabsf(dy * s->cos - dx * s->sin + 1.5f * along * along * s->bend);
        if (fabsf(along) > s->length || across > 0.002f) continue;
        deepest = fmaxf(deepest, s->depth * (1 - along * along / (s->length * s->length)) * (1 - smooth_between(0.3f * s->width, 1.3f * s->width, across)));
    }
    return deepest;
}

// Red: light or dark, green: where rust begins, blue: pits
static float metal_at(float u, float v, float *rgb) {
    float brushed = 0.6f * value_noise(u, v, 6, 512, 11) + 0.4f * value_noise(u, v, 14, 900, 12);
    float stains = layered_noise(u, v, 5, 5, 5, 21), dents = value_noise(u, v, 9, 9, 31), pits = layered_noise(u, v, 60, 60, 3, 41);
    float scratch = scratches_at(u, v), rust = layered_noise(u, v, 4, 4, 7, 61);
    pits = smooth_between(0.74f, 0.88f, pits);
    rgb[0] = fminf(1, fmaxf(0, 0.5f + 0.30f * (brushed - 0.5f) + 0.55f * (stains - 0.5f) + 0.30f * scratch - 0.22f * pits));
    rgb[1] = smooth_between(0.25f, 0.75f, rust);
    rgb[2] = pits;
    return 0.6f + 0.35f * (dents - 0.5f) + 0.03f * brushed - 0.10f * scratch - 0.07f * pits;
}

static float ice_at(float u, float v, float *rgb, float *rough) {
    float a = layered_noise(u, v, 5, 5, 4, 301) - 0.5f;
    float b = layered_noise(u, v, 5, 5, 4, 313) - 0.5f;
    float crack1 = expf(-fabsf(layered_noise(u + 0.14f * a, v + 0.14f * b, 6, 6, 4, 331) - 0.5f) * 42.0f);
    float crack2 = expf(-fabsf(layered_noise(u - 0.10f * b, v + 0.10f * a, 12, 12, 3, 347) - 0.5f) * 34.0f);
    float frost = smooth_between(0.46f, 0.78f, layered_noise(u, v, 8, 8, 5, 359));
    float crystal = layered_noise(u + 0.05f * a, v - 0.05f * b, 16, 16, 3, 373);
    float bright = 0.84f + 0.12f * crystal + 0.10f * crack1 + 0.06f * crack2 + 0.06f * frost;
    rgb[0] = fminf(1.0f, bright * 0.86f + 0.08f * frost);
    rgb[1] = fminf(1.0f, bright * 0.94f + 0.04f * frost);
    rgb[2] = fminf(1.0f, bright * 1.00f);
    if (rough != NULL) *rough = fminf(1.0f, 0.10f + 0.62f * frost + 0.25f * crack1);
    return 0.66f + 0.18f * (crystal - 0.5f) - 0.26f * crack1 - 0.12f * crack2 + 0.08f * frost;
}

static float carpet_at(float u, float v, float *rgb, float *rough) {
    float tu = fmodf(u * 48.0f, 1.0f), tv = fmodf(v * 48.0f, 1.0f);
    float twill = 0.5f + 0.5f * sinf(6.2832f * (tu + (((int) floorf(v * 48.0f) & 1) ? tv : -tv)));
    float fiber = layered_noise(u, v, 96, 96, 3, 401);
    float nap = layered_noise(u, v, 6, 6, 4, 419);
    float light = 0.80f + 0.12f * twill + 0.09f * (fiber - 0.5f) + 0.10f * (nap - 0.5f);
    rgb[0] = fminf(1.0f, light * 0.96f);
    rgb[1] = fminf(1.0f, light * 0.92f);
    rgb[2] = fminf(1.0f, light * 0.90f);
    if (rough != NULL) *rough = 0.82f + 0.14f * (1.0f - twill);
    return 0.45f + 0.28f * twill + 0.22f * fiber;
}

static float tiles_at(float u, float v, float *rgb, float *rough) {
    float gu = fmodf(u * 4.0f, 1.0f), gv = fmodf(v * 4.0f, 1.0f);
    float edge = fminf(fminf(gu, 1.0f - gu), fminf(gv, 1.0f - gv));
    float bevel = smooth_between(0.008f, 0.026f, edge);
    int tx = (int) floorf(u * 4.0f), ty = (int) floorf(v * 4.0f);
    float tone = 0.94f + 0.10f * lattice(tx, ty, 4, 4, 461);
    float m[3];
    marble_at(u + 0.13f * tx, v + 0.21f * ty, m);
    for (int k = 0; k < 3; k++) {
        rgb[k] = fminf(1.0f, (0.52f + 0.48f * bevel) * m[k] * tone);
    }
    if (rough != NULL) *rough = 0.90f - 0.76f * bevel;
    return 0.16f + 0.74f * bevel + 0.08f * (m[0] - 0.7f);
}

static float plaster_at(float u, float v, float *rgb, float *rough) {
    float trowel = layered_noise(u, v, 5, 5, 4, 503);
    float grain = layered_noise(u, v, 48, 48, 3, 521);
    float fine = value_noise(u, v, 192, 192, 541);
    float light = 0.89f + 0.09f * (trowel - 0.5f) + 0.05f * (grain - 0.5f) + 0.05f * (fine - 0.5f);
    rgb[0] = fminf(1.0f, light * 1.00f);
    rgb[1] = fminf(1.0f, light * 0.985f);
    rgb[2] = fminf(1.0f, light * 0.955f);
    if (rough != NULL) *rough = 0.58f + 0.28f * (1.0f - trowel);
    return 0.52f + 0.24f * (trowel - 0.5f) + 0.16f * (grain - 0.5f) + 0.12f * (fine - 0.5f);
}

static float darkwood_at(float u, float v, float *rgb, float *rough) {
    int plank = (int) floorf(u * 5.0f);
    float px = fmodf(u * 5.0f, 1.0f);
    float seam = smooth_between(0.015f, 0.055f, fminf(px, 1.0f - px));
    float shift = lattice(plank, 0, 5, 1, 563);
    float base[3];
    float h = wood_at(fmodf(px * 0.65f + 0.17f, 1.0f), fmodf(v + shift, 1.0f), 0.5f, 577 + plank * 13, base);
    float tone = 0.76f + 0.18f * lattice(plank, 1, 5, 2, 587);
    rgb[0] = fminf(1.0f, base[0] * tone * (0.42f + 0.58f * seam));
    rgb[1] = fminf(1.0f, base[1] * tone * 0.90f * (0.42f + 0.58f * seam));
    rgb[2] = fminf(1.0f, base[2] * tone * 0.84f * (0.42f + 0.58f * seam));
    if (rough != NULL) *rough = fminf(1.0f, 0.88f - 0.52f * seam + 0.20f * (0.6f - h));
    return (0.15f + 0.85f * seam) * (0.35f + 0.85f * h);
}

static float brass_at(float u, float v, float *rgb, float *rough) {
    float brushed = 0.65f * value_noise(u, v, 8, 384, 607) + 0.35f * value_noise(u, v, 24, 768, 619);
    float patina = layered_noise(u, v, 6, 6, 4, 631);
    float scratch = scratches_at(u, v);
    float light = 0.80f + 0.16f * brushed + 0.10f * (patina - 0.5f) + 0.10f * scratch;
    rgb[0] = fminf(1.0f, light * 1.00f);
    rgb[1] = fminf(1.0f, light * 0.87f);
    rgb[2] = fminf(1.0f, light * 0.58f);
    if (rough != NULL) *rough = fminf(1.0f, 0.22f + 0.26f * patina);
    return 0.52f + 0.14f * (brushed - 0.5f) - 0.12f * scratch;
}

static float basalt_at(float u, float v, float *rgb, float *rough) {
    float n1 = layered_noise(u, v, 6, 6, 5, 701);
    float n2 = layered_noise(u + 0.12f * n1, v - 0.10f * n1, 12, 12, 4, 719);
    float crack = expf(-fabsf(n2 - 0.5f) * 32.0f);
    float facet = smooth_between(0.25f, 0.75f, n1);
    float mineral = value_noise(u, v, 96, 96, 733);
    float light = 0.52f + 0.30f * facet - 0.26f * crack + 0.08f * mineral;
    rgb[0] = fminf(1.0f, fmaxf(0.05f, light * 0.98f));
    rgb[1] = fminf(1.0f, fmaxf(0.05f, light * 0.94f));
    rgb[2] = fminf(1.0f, fmaxf(0.05f, light * 0.96f));
    if (rough != NULL) *rough = fminf(1.0f, 0.45f + 0.45f * crack + 0.20f * (1.0f - facet));
    return 0.20f + 0.66f * facet - 0.28f * crack + 0.10f * (mineral - 0.5f);
}

static float wetstone_at(float u, float v, float *rgb, float *rough) {
    float row = floorf(v * 5.0f);
    float su = fmodf(u * 4.0f + ((int) row % 2 ? 0.5f : 0.0f), 1.0f);
    float sv = fmodf(v * 5.0f, 1.0f);
    float wobble = (layered_noise(u, v, 10, 10, 3, 809) - 0.5f) * 0.06f;
    float edge = fminf(fminf(su, 1.0f - su), fminf(sv, 1.0f - sv)) + wobble;
    float stone = smooth_between(0.03f, 0.11f, edge);
    float bump = layered_noise(u, v, 14, 14, 4, 821);
    float tone = 0.84f + 0.20f * lattice((int) floorf(u * 4.0f + ((int) row % 2 ? 0.5f : 0.0f)), (int) row, 4, 5, 829);
    float light = (0.48f + 0.52f * stone) * (0.76f + 0.24f * bump) * tone;
    rgb[0] = fminf(1.0f, light * 0.93f);
    rgb[1] = fminf(1.0f, light * 0.97f);
    rgb[2] = fminf(1.0f, light * 1.00f);
    if (rough != NULL) *rough = fminf(1.0f, 0.90f - 0.66f * stone + 0.15f * (1.0f - bump));
    return 0.14f + 0.72f * stone + 0.16f * (bump - 0.5f);
}

static float canvas_at(float u, float v, float *rgb, float *rough) {
    float warp = 0.5f + 0.5f * sinf(6.2832f * u * 110.0f);
    float weft = 0.5f + 0.5f * sinf(6.2832f * v * 110.0f);
    float weave = 0.5f * (warp + weft);
    float stroke = layered_noise(u, v, 12, 32, 3, 881);
    float light = 0.90f + 0.08f * weave + 0.06f * (stroke - 0.5f);
    rgb[0] = fminf(1.0f, light);
    rgb[1] = fminf(1.0f, light * 0.99f);
    rgb[2] = fminf(1.0f, light * 0.97f);
    if (rough != NULL) *rough = 0.55f + 0.30f * (1.0f - weave);
    return 0.45f + 0.35f * weave + 0.20f * (stroke - 0.5f);
}

static float stump_at(float u, float v, float *rgb, float *rough) {
    float dx = u - 0.5f, dy = v - 0.5f;
    float r = sqrtf(dx * dx + dy * dy);
    float ang = atan2f(dy, dx);
    float warp = 0.022f * (layered_noise(u, v, 4, 4, 3, 911) - 0.5f)
                 + 0.010f * sinf(ang * 3.0f + 0.7f) * smooth_between(0.04f, 0.35f, r)
                 + 0.006f * cosf(ang * 5.0f - 1.2f) * smooth_between(0.10f, 0.42f, r);
    float rw = fmaxf(0.0f, r + warp);
    float ringPos = rw * 24.0f + 0.28f * layered_noise(u, v, 10, 10, 3, 937);
    float ringF = ringPos - floorf(ringPos);
    float darkRing = smooth_between(0.68f, 0.88f, ringF) * (1.0f - smooth_between(0.92f, 1.0f, ringF));
    float grain = layered_noise(u, v, 24, 24, 3, 953);
    float fine = layered_noise(u, v, 48, 48, 2, 971);
    // Subtle radial drying cracks radiating from near the heartwood
    float crackAngle = fmodf((ang + 3.14159265f) / 6.2831853f * 7.0f + 0.35f * (layered_noise(u, v, 6, 6, 2, 983) - 0.5f), 1.0f);
    if (crackAngle < 0.0f) crackAngle += 1.0f;
    float crackDist = fabsf(crackAngle - 0.5f) * (0.35f + rw * 5.0f);
    float crack = (1.0f - smooth_between(0.006f, 0.032f, crackDist)) * smooth_between(0.03f, 0.14f, rw) * (1.0f - smooth_between(0.32f, 0.45f, rw)) * 0.72f;
    float heart = 1.0f - smooth_between(0.05f, 0.34f, rw);
    float barkRim = smooth_between(0.42f, 0.47f, rw);
    const float sap[3] = { 0.84f, 0.65f, 0.38f };
    const float heartCol[3] = { 0.68f, 0.46f, 0.24f };
    const float late[3] = { 0.52f, 0.31f, 0.14f };
    const float bark[3] = { 0.30f, 0.18f, 0.10f };
    for (int c = 0; c < 3; c++) {
        float base = sap[c] + (heartCol[c] - sap[c]) * heart;
        base = base + (late[c] - base) * (0.68f * darkRing);
        base *= 0.90f + 0.16f * (grain - 0.5f) + 0.08f * (fine - 0.5f);
        base = base + (bark[c] - base) * barkRim;
        base *= 1.0f - 0.58f * crack;
        rgb[c] = fminf(1.0f, fmaxf(0.0f, base));
    }
    float h = 0.56f + 0.16f * (1.0f - darkRing) + 0.10f * (grain - 0.5f) + 0.12f * barkRim - 0.38f * crack;
    if (rough != NULL) *rough = 0.52f + 0.26f * darkRing + 0.18f * barkRim + 0.15f * crack;
    return fminf(1.0f, fmaxf(0.0f, h));
}

static void draw_material(const char *kind, float *px, float *height, float *rough, int w) {
    for (int y = 0; y < w; y++) {
        for (int x = 0; x < w; x++) {
            size_t i = (size_t) y * w + x;
            float u = (x + 0.5f) / w, v = (y + 0.5f) / w, h = 0.5f, r = 0.5f;
            if (strcmp(kind, "=wood") == 0) {
                // Without a center, so that it can repeat
                h = wood_at(u, v, 0, 7, &px[4 * i]);
                float other[3], k = smooth_between(0.0f, 0.12f, fminf(u, 1 - u)) * smooth_between(0.0f, 0.12f, fminf(v, 1 - v));
                float h2 = wood_at(fmodf(u + 0.5f, 1), fmodf(v + 0.5f, 1), 0, 7, other);
                for (int c = 0; c < 3; c++) px[4 * i + c] = other[c] + (px[4 * i + c] - other[c]) * k;
                h = h2 + (h - h2) * k;
                r = 0.45f + 0.35f * (0.6f - h);
            } else if (strcmp(kind, "=metal") == 0) {
                h = metal_at(u, v, &px[4 * i]);
                r = 0.30f + 0.55f * px[4 * i + 1];
            } else if (strcmp(kind, "=door") == 0) {
                h = door_at(u, v, &px[4 * i]);
                r = 0.42f + 0.35f * (0.6f - h);
            } else if (strcmp(kind, "=ice") == 0) {
                h = ice_at(u, v, &px[4 * i], &r);
            } else if (strcmp(kind, "=carpet") == 0) {
                h = carpet_at(u, v, &px[4 * i], &r);
            } else if (strcmp(kind, "=tiles") == 0) {
                h = tiles_at(u, v, &px[4 * i], &r);
            } else if (strcmp(kind, "=plaster") == 0) {
                h = plaster_at(u, v, &px[4 * i], &r);
            } else if (strcmp(kind, "=darkwood") == 0) {
                h = darkwood_at(u, v, &px[4 * i], &r);
            } else if (strcmp(kind, "=brass") == 0) {
                h = brass_at(u, v, &px[4 * i], &r);
            } else if (strcmp(kind, "=basalt") == 0) {
                h = basalt_at(u, v, &px[4 * i], &r);
            } else if (strcmp(kind, "=wetstone") == 0) {
                h = wetstone_at(u, v, &px[4 * i], &r);
            } else if (strcmp(kind, "=canvas") == 0) {
                h = canvas_at(u, v, &px[4 * i], &r);
            } else if (strcmp(kind, "=stump") == 0) {
                h = stump_at(u, v, &px[4 * i], &r);
            } else {
                marble_at(u, v, &px[4 * i]);
                r = 0.16f + 0.25f * (1.0f - px[4 * i]);
                if (strcmp(kind, "=fluted") == 0) {
                    // Eight round grooves with narrow strips between them
                    float t = (fmodf(8 * u, 1) - 0.5f) / 0.41f;
                    h = 0.95f - 0.85f * (fabsf(t) < 1 ? sqrtf(1 - t * t) : 0);
                    for (int c = 0; c < 3; c++) px[4 * i + c] *= 0.86f + 0.14f * h;
                }
            }
            px[4 * i + 3] = 1;
            if (height != NULL) height[i] = h;
            if (rough != NULL) rough[i] = r;
        }
    }
}

// Yellow lichen on stones looks like spilled paint, again and again on each wall. It gets the color of what is around it.
static void scrub(float *px, int w) {
    size_t n = (size_t) w * w;
    float *amount = malloc(n * sizeof(float)), *channel = malloc(n * sizeof(float)), *low[3];
    for (size_t i = 0; i < n; i++) {
        const float *p = &px[4 * i];
        float saturation = (p[0] - p[2]) / fmaxf(p[0], 0.01f), yellow = p[1] / fmaxf(p[0], 0.01f);
        amount[i] = fminf(fmaxf((saturation - 0.42f) / 0.14f, 0), 1) * fminf(fmaxf((yellow - 0.60f) / 0.08f, 0), 1) * fminf(fmaxf((p[0] - 0.42f) / 0.10f, 0), 1)
                    * (p[1] <= p[0] ? 1 : 0);
    }
    float *wider = blurred(amount, w, 3);
    for (int k = 0; k < 3; k++) {
        for (size_t i = 0; i < n; i++) channel[i] = px[4 * i + k];
        low[k] = blurred(channel, w, w / 16);
    }
    for (size_t i = 0; i < n; i++) {
        float *p = &px[4 * i], a = fminf(fmaxf(amount[i], 2.5f * wider[i]), 1);
        float light = 0.3f * p[0] + 0.59f * p[1] + 0.11f * p[2], around = 0.3f * low[0][i] + 0.59f * low[1][i] + 0.11f * low[2][i];
        light *= 1 - 0.18f * a;
        for (int k = 0; k < 3; k++) p[k] += (low[k][i] * light / fmaxf(around, 0.02f) - p[k]) * a;
    }
    for (int k = 0; k < 3; k++) free(low[k]);
    free(amount), free(wider), free(channel);
}

static const char *field(const struct Line *line, int i) {
    return i < line->count ? line->f[i] : "";
}

static void make_photo(const struct Line *f, const char *dir, const char *out, float mean[3]) {
    const char *name = field(f, 1), *mapping = field(f, 2), *file = f->count > 8 ? f->f[8] : name;
    const float depth = atof(field(f, 4));
    const bool blocks = strcmp(field(f, 9), "blocks") == 0, drawn = file[0] == '=';
    const struct Path jpg = path_of("%s/%s.jpg", dir, file, ""), disp = path_of("%s/%s_disp.jpg", dir, file, "");
    const struct Path rough_jpg = path_of("%s/%s_rough.jpg", dir, file, "");
    int w = COLOR_SIZE, h = COLOR_SIZE;
    size_t n = (size_t) w * h;
    float *px = drawn ? malloc(n * 4 * sizeof(float)) : load(jpg.s, &w, &h, true);
    if (drawn) draw_material(file, px, NULL, NULL, w);
    if (blocks) build_blocks(px, NULL, w);
    float *channel = malloc(n * sizeof(float));
    uint8_t *bytes = malloc(n * 4);
    if (!drawn && strcmp(mapping, "masonry") == 0) scrub(px, w);

    // Even out large patches, which would show when the photo repeats
    for (int k = 0; k < 3; k++) {
        double sum = 0;
        for (size_t i = 0; i < n; i++) sum += channel[i] = px[4 * i + k];
        mean[k] = sum / n;
        float *low = blurred(channel, w, w / 10);
        sum = 0;
        for (size_t i = 0; i < n; i++) {
            float v = drawn ? channel[i] : fminf(1, channel[i] * powf(mean[k] / fmaxf(low[i], 0.02f), 0.7f));
            sum += v;
            bytes[4 * i + k] = v * 255 + 0.5f;
        }
        mean[k] = sum / n;
        free(low);
    }
    for (size_t i = 0; i < n; i++) bytes[4 * i + 3] = 255;
    save(path_of("%s/%s.jpg", out, name, "").s, bytes, w, false);
    free(px);
    free(channel);

    w = h = RELIEF_SIZE;
    n = (size_t) w * h;
    px = drawn ? malloc(n * 4 * sizeof(float)) : load(jpg.s, &w, &h, true);
    float *map = drawn ? NULL : load(disp.s, &w, &h, false);
    float *rough_map = drawn ? NULL : load(rough_jpg.s, &w, &h, false);
    float *fine = malloc(n * sizeof(float)), *height = malloc(n * sizeof(float));
    float *rough = malloc(n * sizeof(float));
    const float weights[3] = { atof(field(f, 5)), atof(field(f, 6)), atof(field(f, 7)) };
    if (drawn) draw_material(file, px, height, rough, w);
    for (size_t i = 0; i < n; i++) {
        const float *p = &px[4 * i];
        fine[i] = 0.3f * p[0] + 0.59f * p[1] + 0.11f * p[2];
        if (!drawn) {
            height[i] = map != NULL ? map[4 * i] : weights[0] * p[0] + weights[1] * p[1] + weights[2] * p[2];
            rough[i] = rough_map != NULL ? rough_map[4 * i] : fminf(1.0f, fmaxf(0.0f, 0.72f - 0.45f * height[i]));
        }
    }
    if (blocks) build_blocks(px, height, w);
    // Small details come from the light and dark spots, the shape from the smoothed height
    float *fine_low = blurred(fine, w, 3);
    for (size_t i = 0; i < n; i++) fine[i] -= fine_low[i];
    // Without the wide bumps, which would hide the small ones and show when the photo repeats
    if (!blocks && !drawn) {
        float *wide = blurred(height, w, w / 12);
        for (size_t i = 0; i < n; i++) height[i] -= wide[i];
        free(wide);
        normalize_range(height, n);
    }
    const bool natural = strcmp(mapping, "natural") == 0;
    float *shape = blurred(height, w, map != NULL || drawn ? 1 : natural ? 3 : 2);
    for (size_t i = 0; i < n && !drawn; i++) shape[i] += (map != NULL ? 0.08f : natural ? 0.12f : 0.25f) * fine[i];
    float *around = blurred(shape, w, w / 60);

    write_relief_rough(shape, around, rough, w, depth, bytes);
    save(path_of("%s/%s_relevo.png", out, name, "").s, bytes, w, true);
    free(px), free(map), free(rough_map), free(fine), free(fine_low), free(height), free(rough), free(shape), free(around), free(bytes);
}

static void copy_file(const char *from, const char *to) {
    char buffer[1 << 16];
    size_t size;
    FILE *in = fopen(from, "rb"), *out = in != NULL ? fopen(to, "wb") : NULL;
    bool good = out != NULL;
    while (good && (size = fread(buffer, 1, sizeof(buffer), in)) > 0) good = fwrite(buffer, 1, size, out) == size;
    good = good && !ferror(in);
    if (in != NULL) fclose(in);
    if (out != NULL && fclose(out) != 0) good = false;
    if (!good) {
        fprintf(stderr, "can't copy %s\n", from);
        exit(1);
    }
}

// Writes an image no larger than this
static void copy_image(const char *from, const char *to, int max_size) {
    int w, h, channels;
    if (!stbi_info(from, &w, &h, &channels)) {
        fprintf(stderr, "can't read %s\n", from);
        exit(1);
    }
    make_folders(to);
    if (MAX(w, h) <= max_size) {
        copy_file(from, to);
        return;
    }
    const float scale = (float) max_size / MAX(w, h);
    w = MAX(1, lroundf(w * scale)), h = MAX(1, lroundf(h * scale));
    float *px = load(from, &w, &h, true);
    uint8_t *bytes = malloc((size_t) w * h * 4);
    for (size_t i = 0; i < (size_t) w * h * 4; i++) bytes[i] = px[i] * 255 + 0.5f;
    save_sizes(to, bytes, w, h, true);
    free(px), free(bytes);
}

// The original skies are 248x248 with 32x32 tiles, each sharing its last row and column with the next
static void cut_sky(const char *from, const char *name, const char *out) {
    int w = 0, h = 0;
    float *px = load(from, &w, &h, true);
    const int size = w * 32 / 248;
    uint8_t *bytes = malloc((size_t) size * size * 4);
    for (int tile = 0; tile < 64; tile++) {
        int x0 = w * (tile % 8) * 31 / 248, y0 = h * (tile / 8) * 31 / 248;
        for (int y = 0; y < size; y++) {
            for (int x = 0; x < size; x++) {
                const float *p = &px[4 * ((size_t) MIN(y0 + y, h - 1) * w + (x0 + x) % w)];
                for (int k = 0; k < 4; k++) bytes[4 * ((size_t) y * size + x) + k] = p[k] * 255 + 0.5f;
            }
        }
        // Counted with the first two columns repeated
        char index[8];
        snprintf(index, sizeof(index), "%d", tile / 8 * 10 + tile % 8);
        save(path_of("%s/textures/skybox_tiles/%s.%s.rgba16.jpg", out, name, index).s, bytes, size, false);
    }
    free(bytes);
    free(px);
}

// Boosts warm molten/emissive pixels in lava textures so bloom wraps them naturally
static void boost_emissive(const char *path) {
    int w = 0, h = 0;
    float *px = load(path, &w, &h, true);
    uint8_t *bytes = malloc((size_t) w * h * 4);
    for (size_t i = 0; i < (size_t) w * h; i++) {
        float r = px[4 * i], g = px[4 * i + 1], b = px[4 * i + 2], a = px[4 * i + 3];
        float warmth = fmaxf(0.0f, r - b * 1.15f);
        float hot = smooth_between(0.32f, 0.72f, warmth) * smooth_between(0.45f, 0.85f, r);
        r = fminf(1.0f, r + hot * 0.32f);
        g = fminf(1.0f, g + hot * 0.22f);
        b = fminf(1.0f, b + hot * 0.06f);
        bytes[4 * i + 0] = r * 255 + 0.5f;
        bytes[4 * i + 1] = g * 255 + 0.5f;
        bytes[4 * i + 2] = b * 255 + 0.5f;
        bytes[4 * i + 3] = a * 255 + 0.5f;
    }
    save_sizes(path, bytes, w, h, true);
    free(px), free(bytes);
}

// Makes the relief of an image from its light and dark places. Returns whether parts of it are cut out.
static bool make_own(const char *path, const char *to, float depth) {
    int src_w = 0, src_h = 0, channels = 0;
    int target = OWN_SIZE;
    if (stbi_info(path, &src_w, &src_h, &channels) && MAX(src_w, src_h) >= 768) {
        target = OWN_MAX_SIZE;
    }
    int w = target, h = target;
    size_t n = (size_t) w * h, clear = 0;
    float *px = load(path, &w, &h, true);
    float *height = malloc(n * sizeof(float));
    double sum = 0, weight = 1e-6;
    for (size_t i = 0; i < n; i++) {
        const float *p = &px[4 * i];
        height[i] = 0.3f * p[0] + 0.59f * p[1] + 0.11f * p[2];
        sum += height[i] * p[3], weight += p[3];
        clear += p[3] < 0.5f;
    }
    for (size_t i = 0; i < n; i++) height[i] += (sum / weight - height[i]) * (1 - px[4 * i + 3]);
    float *wide = blurred(height, w, w / 8), *shape;
    double var = 0;
    for (size_t i = 0; i < n; i++) height[i] -= wide[i], var += height[i] * height[i];
    // Smooth images stay smooth
    depth *= fmin(1, sqrt(var / n) / 0.09);
    normalize_range(height, n);
    shape = blurred(height, w, 1);
    uint8_t *bytes = malloc(n * 4);
    float *around = blurred(shape, w, w / 40);
    write_relief(shape, around, w, depth, bytes);
    save(to, bytes, w, true);
    free(px), free(height), free(wide), free(shape), free(around), free(bytes);
    return clear > n / 100;
}

// A side of the metal box, with the colors and the six rivets on each side of the original
static float box_at(float u, float v, float *rgb) {
    const float frame = 0.118f, line = 0.052f, radius = 0.0185f;
    float du = fminf(u, 1 - u), dv = fminf(v, 1 - v), d = fminf(du, dv);
    float mottled = layered_noise(u, v, 5, 5, 6, 71), fine = layered_noise(u, v, 90, 90, 3, 73), grime = layered_noise(u, v, 7, 7, 5, 75);
    float height, away = 1;
    for (int i = 0; i < 6; i++) {
        float at = line + i * (1 - 2 * line) / 5;
        away = fminf(away, fminf(hypotf(du - line, v - at), hypotf(dv - line, u - at)));
    }
    float inside = smooth_between(frame - 0.004f, frame + 0.010f, d);
    if (inside < 1) {
        // Painted beams that meet at an angle, with a weld there
        float seam = fabsf(du - dv), weld = 1 - smooth_between(0.0035f, 0.0075f, seam);
        float red = 0.72f + 0.45f * mottled + 0.12f * (fine - 0.5f);
        rgb[0] = 0.41f * red, rgb[1] = 0.034f * red, rgb[2] = 0.030f * red;
        height = 0.66f + 0.02f * (mottled - 0.5f) - 0.14f * (1 - smooth_between(0, 0.010f, d));
        height += weld * (0.07f + 0.05f * sinf((du + dv) * 900)) - 0.05f * (1 - smooth_between(0.0075f, 0.0105f, seam)) * (1 - weld);
        // The paint is gone from edges and here and there
        float edge = fmaxf(1 - smooth_between(0.0015f, 0.007f, d), smooth_between(frame - 0.009f, frame - 0.002f, d));
        float chip = smooth_between(0.60f, 0.65f, layered_noise(u, v, 34, 34, 4, 77) + 0.12f * edge - 0.09f);
        for (int k = 0; k < 3; k++) rgb[k] += ((float[]) { 0.43f, 0.41f, 0.38f }[k] * (0.8f + 0.4f * fine) - rgb[k]) * chip * 0.85f;
        height -= 0.02f * chip;
        // Dirt around the rivets
        float dirt = (1 - smooth_between(radius, radius * 2.1f, away)) * (0.35f + 0.5f * grime);
        for (int k = 0; k < 3; k++) rgb[k] *= 1 - 0.75f * dirt;
        if (away < radius) {
            float steel = 0.86f + 0.35f * (fine - 0.5f) - 0.35f * smooth_between(0.55f, 0.75f, grime);
            float k2 = away * away / (radius * radius), cover = 1 - smooth_between(0.90f, 1, sqrtf(k2));
            height += (1 - height) * (1 - k2) * (1 + 0.5f * k2);
            for (int k = 0; k < 3; k++) rgb[k] += ((float[]) { 0.56f, 0.50f, 0.47f }[k] * steel - rgb[k]) * cover;
        }
    } else {
        height = 0;
    }
    if (inside > 0) {
        float light = 0.82f + 0.38f * mottled + 0.16f * (fine - 0.5f) + 0.10f * (u + v - 1), plate[3] = { 0.455f * light, 0.455f * light, 0.350f * light };
        // Water has run down from the frame, and dirt stays in the corners
        float down = v - frame, run = smooth_between(0.56f, 0.78f, 0.65f * layered_noise(u, v, 46, 2, 3, 79) + 0.35f * grime + 0.16f * (1 - smooth_between(0, 0.45f, down)));
        float corner = (1 - smooth_between(frame, frame + 0.055f, d)) * (0.45f + 0.7f * grime);
        for (int k = 0; k < 3; k++) {
            plate[k] += ((float[]) { 0.34f, 0.21f, 0.12f }[k] - plate[k]) * 0.45f * run;
            plate[k] *= 1 - 0.55f * corner;
            rgb[k] = inside < 1 ? rgb[k] + (plate[k] - rgb[k]) * inside : plate[k];
        }
        // The plate is not quite even
        float flat = 0.24f + 0.10f * (value_noise(u, v, 4, 4, 81) - 0.5f) + 0.025f * (mottled - 0.5f);
        height += (flat - height) * inside;
    }
    return height;
}

static void draw_box(const char *to, const char *relief, float depth) {
    int w = 1024;
    float *height = malloc((size_t) w * w * sizeof(float));
    uint8_t *bytes = malloc((size_t) w * w * 4);
    for (int y = 0; y < w; y++) {
        for (int x = 0; x < w; x++) {
            float rgb[3];
            height[y * w + x] = box_at((x + 0.5f) / w, (y + 0.5f) / w, rgb);
            for (int k = 0; k < 3; k++) bytes[4 * (y * w + x) + k] = fminf(1, fmaxf(0, rgb[k])) * 255 + 0.5f;
            bytes[4 * (y * w + x) + 3] = 255;
        }
    }
    save(to, bytes, w, true);
    float *shape = blurred(height, w, 2), *around = blurred(shape, w, 12);
    write_relief(shape, around, w, depth, bytes);
    save(relief, bytes, w, true);
    free(height), free(bytes), free(shape), free(around);
}

// Multiplies an image of the pack with the light and dark places of a photo that is already in it
static void lay_on(const char *path, const char *photo, float amount) {
    int w = 0, h = 0;
    float *px = load(path, &w, &h, true);
    int gw = w, gh = h;
    float *grain = load(photo, &gw, &gh, true);
    size_t n = (size_t) w * h;
    uint8_t *bytes = malloc(n * 4);
    double mean = 0;
    for (size_t i = 0; i < n; i++) mean += grain[4 * i] = 0.3f * grain[4 * i] + 0.59f * grain[4 * i + 1] + 0.11f * grain[4 * i + 2];
    mean /= n;
    for (size_t i = 0; i < n; i++) {
        float k = powf(fminf(1.7f, fmaxf(0.25f, grain[4 * i] / mean)), amount);
        for (int c = 0; c < 3; c++) bytes[4 * i + c] = fminf(1, px[4 * i + c] * k) * 255 + 0.5f;
        bytes[4 * i + 3] = px[4 * i + 3] * 255 + 0.5f;
    }
    save_sizes(path, bytes, w, h, true);
    free(px), free(grain), free(bytes);
}

// Adds the grain of wood to the red and orange places of an image, 256 units high like the large doors
static void add_grain(const struct Line *f, const char *root) {
    int w = COLOR_SIZE;
    const struct Path path = path_of("%s/%s.png", root, f->f[0], "");
    const float strength = atof(field(f, 2));
    float *px = load(path.s, &w, &w, true);
    uint8_t *bytes = malloc((size_t) w * w * 4);
    uint32_t seed = 0;
    for (const char *s = f->f[0]; *s != '\0'; s++) seed = seed * 31 + (uint8_t) *s;
    for (int y = 0; y < w; y++) {
        for (int x = 0; x < w; x++) {
            float *p = &px[4 * (y * w + x)], wood[3];
            wood_at(0.6f * x / w, (float) y / w, 0.3f, seed % 1000, wood);
            float orange = p[0] > 0.02f ? 1 - smooth_between(0.5f, 0.68f, p[1] / p[0]) : 0;
            float grain = 1 + orange * strength * (wood[0] / 0.72f - 1);
            for (int k = 0; k < 3; k++) bytes[4 * (y * w + x) + k] = fminf(1, p[k] * grain) * 255 + 0.5f;
            bytes[4 * (y * w + x) + 3] = p[3] * 255 + 0.5f;
        }
    }
    save(path.s, bytes, w, true);
    free(px), free(bytes);
}

// The original image without visible pixels
static void enlarge(const char *name, int radius, const char *root) {
    int w = 512;
    float *px = load(path_of("%s.png", name, "", "").s, &w, &w, true), *channel = malloc((size_t) w * w * sizeof(float));
    uint8_t *bytes = malloc((size_t) w * w * 4);
    for (int k = 0; k < 4; k++) {
        for (int i = 0; i < w * w; i++) channel[i] = px[4 * i + k];
        float *soft = blurred(channel, w, radius);
        for (int i = 0; i < w * w; i++) bytes[4 * i + k] = fminf(1, fmaxf(0, soft[i])) * 255 + 0.5f;
        free(soft);
    }
    save(path_of("%s/%s.png", root, name, "").s, bytes, w, true);
    free(px), free(channel), free(bytes);
}

// The original is not quite empty around the cloud, which shows as a square in the sky
static void draw_cloud(const struct Line *f, const char *root) {
    int w = 512;
    float *px = load(path_of("%s.png", f->f[0], "", "").s, &w, &w, true), *channel = malloc((size_t) w * w * sizeof(float));
    uint8_t *bytes = malloc((size_t) w * w * 4);
    for (int i = 0; i < w * w; i++) channel[i] = px[4 * i + 3];
    float *alpha = blurred(channel, w, atoi(field(f, 2)));
    for (int i = 0; i < w * w; i++) channel[i] = px[4 * i] * px[4 * i + 3];
    float *light = blurred(channel, w, atoi(field(f, 2)));
    for (int i = 0; i < w * w; i++) {
        float u = (i % w + 0.5f) / w, v = (i / w + 0.5f) / w, border = fminf(fminf(u, 1 - u), fminf(v, 1 - v));
        float puffs = layered_noise(u, v, 7, 7, 5, 97) - 0.5f;
        float a = alpha[i] * smooth_between(0.0f, 0.12f, border);
        a = smooth_between(0.10f, 0.80f, a + 0.9f * puffs * (1 - a) * smooth_between(0.04f, 0.3f, a));
        float c = fminf(1, light[i] / fmaxf(alpha[i], 0.05f) + 0.25f * puffs);
        for (int k = 0; k < 3; k++) bytes[4 * i + k] = fmaxf(c, 0.75f) * 255 + 0.5f;
        bytes[4 * i + 3] = a * 240 + 0.5f;
    }
    save(path_of("%s/%s.png", root, f->f[0], "").s, bytes, w, true);
    free(px), free(channel), free(alpha), free(light), free(bytes);
}

// Where lines are drawn. They are measured in pixels of the original, and keep the most opaque of what crosses.
struct Canvas {
    int w, h;
    float scale_x, scale_y;
    uint8_t *bytes; // White, with the lines in the alpha
};
struct Point {
    float x, y;
};

static struct Canvas new_canvas(int w, int h, float scale_x, float scale_y) {
    struct Canvas c = { w, h, scale_x, scale_y, calloc((size_t) w * h, 4) };
    for (size_t i = 0; i < (size_t) w * h; i++) memset(&c.bytes[4 * i], 255, 3);
    return c;
}

// With round ends
static void draw_line(struct Canvas *c, struct Point a, struct Point b, float width) {
    const float r = width / 2, soft = 0.5f / fminf(c->scale_x, c->scale_y), dx = b.x - a.x, dy = b.y - a.y, length = dx * dx + dy * dy;
    const int x0 = MAX(0, (int) ((fminf(a.x, b.x) - r - soft) * c->scale_x) - 1), x1 = MIN(c->w - 1, (int) ((fmaxf(a.x, b.x) + r + soft) * c->scale_x) + 1);
    const int y0 = MAX(0, (int) ((fminf(a.y, b.y) - r - soft) * c->scale_y) - 1), y1 = MIN(c->h - 1, (int) ((fmaxf(a.y, b.y) + r + soft) * c->scale_y) + 1);
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            const float px = (x + 0.5f) / c->scale_x - a.x, py = (y + 0.5f) / c->scale_y - a.y;
            const float t = length > 0 ? fminf(1, fmaxf(0, (px * dx + py * dy) / length)) : 0;
            const float cover = fminf(1, fmaxf(0, (r + soft - hypotf(px - t * dx, py - t * dy)) / (2 * soft)));
            uint8_t *alpha = &c->bytes[4 * ((size_t) y * c->w + x) + 3];
            *alpha = MAX(*alpha, (uint8_t) (cover * 255 + 0.5f));
        }
    }
}

static void draw_curve(struct Canvas *c, struct Point a, struct Point b, struct Point d, struct Point e, float width) {
    enum { STEPS = 24 };
    struct Point last = a;
    for (int i = 1; i <= STEPS; i++) {
        const float t = (float) i / STEPS, u = 1 - t, k[4] = { u * u * u, 3 * u * u * t, 3 * u * t * t, t * t * t };
        const struct Point next = { k[0] * a.x + k[1] * b.x + k[2] * d.x + k[3] * e.x, k[0] * a.y + k[1] * b.y + k[2] * d.y + k[3] * e.y };
        draw_line(c, last, next, width);
        last = next;
    }
}

// A letter of the small font with the shape of the original, but drawn with lines instead of pixels. "=" rounds the pixels.
static void draw_glyph(const struct Line *f, const char *root) {
    enum { SIZE = 256 };
    int w = 0, h = 0;
    float *px = load(path_of("%s.png", f->f[0], "", "").s, &w, &h, true);
    uint8_t *bytes = calloc(SIZE * SIZE, 4);
    memset(bytes, 255, SIZE * SIZE * 4);
    if (strcmp(field(f, 2), "=") == 0) {
        for (int y = 0; y < SIZE; y++) {
            for (int x = 0; x < SIZE; x++) {
                float sum = 0, weight = 0, at_x = (x + 0.5f) * w / SIZE - 0.5f, at_y = (y + 0.5f) * h / SIZE - 0.5f;
                for (int j = floorf(at_y) - 1; j <= floorf(at_y) + 2; j++) {
                    for (int i = floorf(at_x) - 1; i <= floorf(at_x) + 2; i++) {
                        float k = expf(-((i - at_x) * (i - at_x) + (j - at_y) * (j - at_y)) / 0.62f);
                        sum += k * px[4 * (MIN(MAX(j, 0), h - 1) * w + MIN(MAX(i, 0), w - 1)) + 3], weight += k;
                    }
                }
                bytes[4 * (y * SIZE + x) + 3] = smooth_between(0.40f, 0.48f, sum / weight) * 255;
            }
        }
    } else if (strcmp(field(f, 2), "star") == 0 || strcmp(field(f, 2), "coin") == 0) {
        for (int i = 0; i < SIZE * SIZE; i++) {
            float x = (i % SIZE + 0.5f) / SIZE * 8 - 3.5f, y = (i / SIZE + 0.5f) / SIZE * 8 - 4.2f, inside; // In pixels of the original
            if (strcmp(field(f, 2), "star") == 0) {
                // To the closest of the lines between the points and the inner corners
                float angle = fabsf(remainderf(atan2f(x, -y), 1.256637f)), r = hypotf(x, y);
                float px1 = 1.85f * sinf(0.628319f), py1 = 1.85f * cosf(0.628319f), dx = px1, dy = py1 - 3.9f, qx = r * sinf(angle), qy = r * cosf(angle) - 3.9f;
                inside = (qx * dy - qy * dx) / hypotf(dx, dy);
            } else {
                y += 0.2f;
                float outer = (1 - hypotf(x / 3.4f, y / 3.9f)) * 3.4f, inner = (hypotf(x / 2.3f, y / 2.8f) - 1) * 2.3f;
                inside = fmaxf(fminf(outer, inner), fminf(0.45f - fabsf(x), 1.7f - fabsf(y)));
            }
            bytes[4 * i + 3] = smooth_between(-0.03f, 0.03f, inside) * 255;
        }
    } else {
        // Lines through the middle of the pixels that touch, which are then straightened
        enum { MOST = 64 };
        struct Point at[MOST], from[MOST];
        bool ink[MOST] = { false }, joined[MOST][MOST] = { { false } }, block[MOST] = { false };
        if (w * h > MOST) {
            fprintf(stderr, "%s is too large to be drawn with lines\n", f->f[0]);
            exit(1);
        }
        for (int i = 0; i < w * h; i++) {
            ink[i] = px[4 * i + 3] > 0.5f;
            at[i] = from[i] = (struct Point) { i % w + 0.5f, i / w + 0.5f };
        }
        for (int i = 0; i < w * h; i++) {
            for (int j = 0; ink[i] && j < i; j++) {
                int x = abs(i % w - j % w), y = abs(i / w - j / w);
                bool corner = ink[i / w * w + j % w] || ink[j / w * w + i % w];
                joined[i][j] = joined[j][i] = ink[j] && (x + y == 1 || (x == 1 && y == 1 && !corner));
            }
        }
        for (int y = 0; y < h - 1; y++) {
            for (int x = 0; x < w - 1; x++) {
                int i = y * w + x;
                if (ink[i] && ink[i + 1] && ink[i + w] && ink[i + w + 1]) block[i] = block[i + 1] = block[i + w] = block[i + w + 1] = true;
            }
        }
        for (int step = 0; step < 12; step++) {
            struct Point next[MOST];
            memcpy(next, at, sizeof(at));
            for (int i = 0; i < w * h; i++) {
                int count = 0;
                struct Point sum = { 0, 0 };
                for (int j = 0; j < w * h; j++) {
                    if (joined[i][j]) count++, sum.x += at[j].x, sum.y += at[j].y;
                }
                if (count == 2 && !block[i]) {
                    float x = (at[i].x + sum.x / 2) / 2 - from[i].x, y = (at[i].y + sum.y / 2) / 2 - from[i].y, far = fmaxf(hypotf(x, y) / 0.3f, 1);
                    next[i] = (struct Point) { from[i].x + x / far, from[i].y + y / far };
                }
            }
            memcpy(at, next, sizeof(at));
        }
        struct Canvas c = new_canvas(SIZE, SIZE, SIZE / (float) w, SIZE / (float) h);
        for (int i = 0; i < w * h; i++) {
            int others[MOST], count = 0;
            for (int j = 0; j < w * h; j++) {
                if (joined[i][j]) others[count++] = j;
            }
            if (!ink[i]) continue;
            const struct Point p = at[i];
            if (count == 2 && !block[i]) {
                // A curve between the middles of both lines. As a cubic one, its ends are pulled two thirds of the way.
                const struct Point a = { (at[others[0]].x + p.x) / 2, (at[others[0]].y + p.y) / 2 }, b = { (at[others[1]].x + p.x) / 2, (at[others[1]].y + p.y) / 2 };
                draw_curve(&c, a, (struct Point) { a.x + (p.x - a.x) * 2 / 3, a.y + (p.y - a.y) * 2 / 3 },
                           (struct Point) { b.x + (p.x - b.x) * 2 / 3, b.y + (p.y - b.y) * 2 / 3 }, b, 1);
            } else {
                draw_line(&c, p, p, 1);
                for (int j = 0; j < count; j++) draw_line(&c, p, (struct Point) { (at[others[j]].x + p.x) / 2, (at[others[j]].y + p.y) / 2 }, 1);
            }
            if (block[i] && i + w + 1 < w * h && i % w < w - 1 && block[i + 1] && block[i + w] && block[i + w + 1]) {
                for (int k = 0; k <= 4; k++) draw_line(&c, (struct Point) { p.x, p.y + k / 4.0f }, (struct Point) { p.x + 1, p.y + k / 4.0f }, 0.3f);
            }
        }
        memcpy(bytes, c.bytes, SIZE * SIZE * 4);
        free(c.bytes);
    }
    save(path_of("%s/%s.png", root, f->f[0], "").s, bytes, SIZE, true);
    free(px), free(bytes);
}

// White lines through the points, with the curves of a Catmull-Rom spline
static void draw_strokes(const struct Line *f, const char *root) {
    int w = 0, h = 0, n = 0;
    const int scale = 16;
    const float width = atof(field(f, 2));
    struct Point p[64];
    free(load(path_of("%s.png", f->f[0], "", "").s, &w, &h, true));
    struct Canvas c = new_canvas(w * scale, h * scale, scale, scale);
    for (int i = 3; i <= f->count; i++) {
        float x, y;
        if (i < f->count && n < 64 && sscanf(f->f[i], "%f,%f", &x, &y) == 2) {
            p[n++] = (struct Point) { x, y };
            continue;
        }
        for (int j = 0; j + 1 < n; j++) {
            const struct Point a = p[MAX(j - 1, 0)], b = p[j], d = p[j + 1], e = p[MIN(j + 2, n - 1)];
            draw_curve(&c, b, (struct Point) { b.x + (d.x - a.x) / 6, b.y + (d.y - a.y) / 6 }, (struct Point) { d.x - (e.x - b.x) / 6, d.y - (e.y - b.y) / 6 }, d, width);
        }
        n = 0;
    }
    save_sizes(path_of("%s/%s.png", root, f->f[0], "").s, c.bytes, c.w, c.h, true);
    free(c.bytes);
}

static struct Lines read_recipe(const char *path) {
    struct Lines lines = { 0, NULL };
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        fprintf(stderr, "can't read %s\n", path);
        exit(1);
    }
    static char text[1 << 16];
    while (fgets(text, sizeof(text), file) != NULL) {
        if (text[0] == '#') continue;
        struct Line line = { 0, malloc(MAX_FIELDS * sizeof(char *)) };
        for (char *s = strtok(text, " \t\r\n"); s != NULL && line.count < MAX_FIELDS; s = strtok(NULL, " \t\r\n")) line.f[line.count++] = strdup(s);
        if (line.count < 3) continue;
        lines.line = realloc(lines.line, (lines.count + 1) * sizeof(struct Line));
        lines.line[lines.count++] = line;
    }
    fclose(file);
    return lines;
}

static void add(struct Lines *lines, const struct Line *line) {
    lines->line = realloc(lines->line, (lines->count + 1) * sizeof(struct Line));
    lines->line[lines->count++] = *line;
}

static int field_index(const struct Line *line, const char *word) {
    for (int i = 0; i < line->count; i++) {
        if (strcmp(line->f[i], word) == 0) return i;
    }
    return -1;
}

static int photo_index(const struct Lines *photos, const char *name) {
    for (int i = photos->count - 1; i >= 0; i--) {
        if (strcmp(photos->line[i].f[1], name) == 0) return i;
    }
    return -1;
}

// Adds the names of the images in a folder and those inside it, without ".png"
static void find_images(const char *root, const char *folder, char ***names, int *count) {
    DIR *dir = opendir(path_of("%s/%s", root, folder, "").s);
    for (struct dirent *entry; dir != NULL && (entry = readdir(dir)) != NULL;) {
        if (entry->d_name[0] == '.') continue;
        const struct Path name = path_of(folder[0] != '\0' ? "%s/%s" : "%s%s", folder, entry->d_name, "");
        const size_t length = strlen(name.s);
        struct stat st;
        if (stat(path_of("%s/%s", root, name.s, "").s, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            find_images(root, name.s, names, count);
        } else if (length > 4 && strcmp(name.s + length - 4, ".png") == 0) {
            *names = realloc(*names, (*count + 1) * sizeof(char *));
            (*names)[*count] = strdup(name.s);
            (*names)[(*count)++][length - 4] = '\0';
        }
    }
    if (dir != NULL) closedir(dir);
}

static void write_replacement(FILE *text, const struct Line *f, const struct Lines *photos, float (*means)[3], const char *images) {
    int w = 0, h = 0;
    struct Path original = path_of("%s", f->f[0], "", "");
    char *hash = strchr(original.s, '#');
    if (hash != NULL) *hash = '\0';
    const bool model = strncmp(original.s, "modelos/", 8) == 0;
    if (model && images == NULL) return;
    float *px = load(model ? path_of("%s/%s.png", images, original.s, "").s : path_of("%s.png", original.s, "", "").s, &w, &h, true);
    const bool railing = strcmp(f->f[1], "railing") == 0, grass = railing || strcmp(f->f[1], "grass") == 0, detail = strcmp(f->f[1], "detail") == 0;
    double sum[2][4] = { { 0 } };
    for (int i = 0; i < w * h; i++) {
        const float *p = &px[4 * i];
        const int part = railing ? i / w >= h * 5 / 32 : grass && p[1] <= p[0] * 1.15f;
        for (int k = 0; k < 3; k++) sum[part][k] += p[k] * p[3];
        sum[part][3] += p[3];
    }
    free(px);
    const int first = photo_index(photos, field(f, 2));
    const float scale = first >= 0 && strcmp(field(&photos->line[first], 9), "blocks") == 0 ? 64 : 32;
    fprintf(text, "%s %s %g %g", f->f[0], railing ? "grass" : f->f[1], w / scale, h / scale);
    for (int part = 0; part < (grass ? 2 : 1); part++) {
        const int photo = photo_index(photos, field(f, part == 0 ? 2 : 4));
        if (photo < 0) {
            fprintf(stderr, "unknown photo for %s\n", f->f[0]);
            exit(1);
        }
        const float *mean = means[photo], greys[3] = { 0.3f, 0.59f, 0.11f };
        float m[3], grey = 0, tint[3];
        fprintf(text, " %d", photo);
        for (int k = 0; k < 3; k++) {
            m[k] = sum[part][k] / fmax(sum[part][3], 1);
            grey += m[k] * greys[k];
        }
        const bool green = m[1] > m[0] * 1.15f && m[1] > m[2] * 1.15f;
        if (green) {
            // Real grass is a little more yellow and darker than in the game
            m[0] = 0.5f * m[0] + 0.5f * m[1] * 0.62f, m[2] = 0.4f * m[2] + 0.6f * m[1] * 0.26f;
            grey = 0.3f * m[0] + 0.59f * m[1] + 0.11f * m[2];
            for (int k = 0; k < 3; k++) m[k] *= fminf(1, 0.5f / grey);
            grey = fminf(grey, 0.5f);
        }
        for (int k = 0; k < 3; k++) {
            // As colorful as the original, but never quite white
            const float target = fminf(0.92f, fmaxf(0.01f, grey + (m[k] - grey) * (green ? 0.95f : 1)));
            tint[k] = detail ? 1 / mean[k] : powf(target / mean[k], atof(field(f, 3)));
        }
        // The photos of grass have hardly any blue, so more of it would make blue spots
        if (green && !detail) tint[2] = fminf(tint[2], 1.3f * fminf(tint[0], tint[1]));
        fprintf(text, " %.3f %.3f %.3f", tint[0], tint[1], tint[2]);
    }
    fprintf(text, "\n");
}

// What the parts of the work share
struct Pack {
    const char *photo_dir, *root, *images;
    struct Path out;
    struct Lines photos, jobs, owned, drawn;
    float (*means)[3];
    char **names;
    bool *cutout;
    atomic_int copied;
};

static void do_photo(int i, void *data) {
    struct Pack *p = data;
    make_photo(&p->photos.line[i], p->photo_dir, p->out.s, p->means[i]);
}

static void do_image(int i, void *data) {
    struct Pack *p = data;
    const char *name = p->names[i];
    const bool sky = strncmp(name, "textures/skyboxes/", 18) == 0;
    bool wanted = sky || strncmp(name, "modelos/", 8) == 0 || exists(path_of("%s.png", name, "", "").s);
    for (int k = 0; k < p->jobs.count; k++) {
        if (strcmp(p->jobs.line[k].f[1], "detail") != 0 && strcmp(p->jobs.line[k].f[0], name) == 0) wanted = false;
    }
    if (!wanted) return;
    const struct Path from = path_of("%s/%s.png", p->images, name, "");
    p->copied++;
    if (sky) {
        cut_sky(from.s, strrchr(name, '/') + 1, p->root);
    } else {
        copy_image(from.s, path_of("%s/%s.png", p->root, name, "").s, 1024);
    }
}

static void do_owned(int i, void *data) {
    struct Pack *p = data;
    const struct Line *f = &p->owned.line[i];
    const char *name = f->f[0];
    struct Path flat = path_of("%s", name, "", ""), from = path_of("%s/%s.png", p->images, name, "");
    const struct Path copy = path_of("%s/%s.png", p->root, name, "");
    for (char *s = flat.s; *s != '\0'; s++) *s = *s == '/' ? '_' : *s;
    const struct Path relief = path_of("%s/%s_relevo.png", p->out.s, flat.s, "");
    const float depth = atof(f->f[2]);
    const int on = field_index(f, "on");
    if (field_index(f, "draw") >= 0) {
        draw_box(copy.s, relief.s, depth);
        return;
    }
    if (!exists(from.s)) {
        enlarge(name, 5, p->root);
        from = copy;
    }
    if (on >= 0) {
        lay_on(copy.s, path_of("%s/%s.jpg", p->out.s, field(f, on + 1), "").s, atof(field(f, on + 2)));
        from = copy;
    }
    if (field_index(f, "glow") >= 0 && exists(copy.s)) {
        boost_emissive(copy.s);
        from = copy;
    }
    p->cutout[i] = make_own(from.s, relief.s, depth);
}

static void do_drawn(int i, void *data) {
    struct Pack *p = data;
    const struct Line *f = &p->drawn.line[i];
    const char *kind = f->f[1];
    if (strcmp(kind, "smooth") == 0) {
        enlarge(f->f[0], atoi(field(f, 2)), p->root);
    } else if (strcmp(kind, "cloud") == 0) {
        draw_cloud(f, p->root);
    } else if (strcmp(kind, "glyph") == 0) {
        draw_glyph(f, p->root);
    } else if (strcmp(kind, "strokes") == 0) {
        draw_strokes(f, p->root);
    } else if (p->images != NULL) {
        add_grain(f, p->root);
    }
}

int main(int argc, char **argv) {
    if (argc != 4 && argc != 5) {
        fprintf(stderr, "usage: make_texture_pack RECIPE PHOTO_DIR OUTPUT_DIR [IMAGE_DIR]\n");
        return 1;
    }
    static const char *const drawings[] = { "strokes", "grain", "smooth", "cloud", "glyph" };
    static struct Pack p;
    const struct Lines recipe = read_recipe(argv[1]);
    p.photo_dir = argv[2], p.root = argv[3], p.images = argc == 5 ? argv[4] : NULL;
    p.out = path_of("%s/materiais", p.root, "", "");
    for (int i = 0; i < recipe.count; i++) {
        const struct Line *f = &recipe.line[i];
        bool drawing = false;
        for (int k = 0; k < 5; k++) drawing = drawing || strcmp(f->f[1], drawings[k]) == 0;
        add(strcmp(f->f[1], "own") == 0 ? &p.owned : drawing ? &p.drawn : strcmp(f->f[0], "photo") == 0 ? &p.photos : &p.jobs, f);
    }
    make_folders(path_of("%s/", p.out.s, "", "").s);
    prepare_scratches(51);
    stbi_write_png_compression_level = 6;

    p.means = calloc(p.photos.count, sizeof(*p.means));
    in_parallel(p.photos.count, do_photo, &p);

    // Under another name until everything is there
    const struct Path list = path_of("%s/materiais.txt", p.root, "", ""), partial = path_of("%s/materiais.novo", p.root, "", "");
    FILE *text = fopen(partial.s, "wb");
    if (text == NULL) {
        fprintf(stderr, "can't write %s\n", partial.s);
        return 1;
    }
    for (int i = 0; i < p.photos.count; i++) {
        char **f = p.photos.line[i].f;
        fprintf(text, "photo %s %s %s %s", f[1], f[2], f[3], f[4]);
        if (p.photos.line[i].count > 11) fprintf(text, " %s %s", f[10], f[11]);
        fprintf(text, "\n");
    }
    for (int i = 0; i < p.jobs.count; i++) write_replacement(text, &p.jobs.line[i], &p.photos, p.means, p.images);

    if (p.images != NULL) {
        int count = 0;
        find_images(p.images, "", &p.names, &count);
        in_parallel(count, do_image, &p);
        p.cutout = calloc(p.owned.count + 1, sizeof(bool));
        in_parallel(p.owned.count, do_owned, &p);
        for (int i = 0; i < p.owned.count; i++) {
            const struct Line *f = &p.owned.line[i];
            const int metal = field_index(f, "metal");
            fprintf(text, "%s %s %s", f->f[0], p.cutout[i] ? "cutout" : "own", f->f[2]);
            if (metal >= 0) fprintf(text, " %s %s %d", field(f, metal + 1), field(f, metal + 2), strcmp(f->f[f->count - 1], "cool") == 0);
            fprintf(text, "\n");
        }
        printf("%d images, %d with relief\n", p.copied, p.owned.count);
    }
    in_parallel(p.drawn.count, do_drawn, &p);
    remove(list.s);
    if (fclose(text) != 0 || rename(partial.s, list.s) != 0) {
        fprintf(stderr, "can't write %s\n", list.s);
        return 1;
    }
    printf("%d photos, %d textures\n", p.photos.count, p.jobs.count);
    return 0;
}
