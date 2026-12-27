// Makes a texture pack for the port from photographs, following a recipe such as tools/realista.txt
// usage: make_texture_pack RECIPE PHOTO_DIR OUTPUT_DIR [IMAGE_DIR]   (run in the root of the repository)
//
// IMAGE_DIR has larger versions of the original images, with the same paths. Those that no photo replaces are
// copied to the pack, and skies are cut into tiles.
//
// photo NAME MAPPING SIZE DEPTH R G B [FILE [LAYOUT [ROUND GLOSS]]]   describes a photo (FILE when its name is another one).
//   With the layout blocks, a wall is built from it like that of the castle: an image is two by two repetitions of the
//   original. Any other word keeps it as it is.
//   Instead of a file, =metal (not colors, but how light, rusty and rough it is), =marble, =fluted (marble with grooves), =wood and =door (as large as a door) are drawn.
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
// TEXTURE cloud RADIUS                 the cloud of the original with finer edges, and nothing around it
// TEXTURE glyph line|=|star|coin       a letter of the small font: the original drawn with lines, or with its pixels rounded
// TEXTURE railing PHOTO TINT PHOTO2     the solid shape of a railing: PHOTO on the handrail, PHOTO2 on the posts
// TEXTURE#relva MODE ...                the same, for what is under the grass or flowers that grow on a texture
// TEXTURE strokes WIDTH X,Y ... / X,Y ...  draws lines through these places of the original, for handwriting
// TEXTURE own DEPTH [on PHOTO AMOUNT] [draw box] [metal SHINE RUST [cool]]
//                                      gives the image from IMAGE_DIR (or the original, enlarged) a relief of its own
//   on:    with the grain of a photo, as if painted on it
//   draw box: a side of the metal box instead: a riveted red frame around a steel plate
//   metal: reflects its surroundings, and has scratches and rust from the photo called metal. With cool only where the
//          image is grey, green or blue, for metal parts on wood.
//
// Images of replacement models are called modelos/NAME, and are looked for in IMAGE_DIR.
//
// The output is materiais.txt and for each photo its colors and its relief (normal, height and hollows).
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <ImageIO/ImageIO.h>

#define COLOR_SIZE 2048
#define RELIEF_SIZE 1024
#define OWN_SIZE 512

static float *load(NSString *path, int *w, int *h, bool required) { // Straight RGBA, 0 to 1
    CGImageSourceRef src = CGImageSourceCreateWithURL((__bridge CFURLRef) [NSURL fileURLWithPath:path], NULL);
    CGImageRef im = src != NULL ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
    if (im == NULL) {
        if (!required) return NULL;
        fprintf(stderr, "can't read %s\n", path.UTF8String);
        exit(1);
    }
    if (*w == 0) *w = (int) CGImageGetWidth(im), *h = (int) CGImageGetHeight(im);
    size_t n = (size_t) *w * *h;
    uint8_t *buf = calloc(n, 4);
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef c = CGBitmapContextCreate(buf, *w, *h, 8, 4 * *w, cs, (uint32_t) kCGImageAlphaPremultipliedLast);
    CGContextSetInterpolationQuality(c, kCGInterpolationHigh);
    CGContextDrawImage(c, CGRectMake(0, 0, *w, *h), im);
    float *px = malloc(n * 4 * sizeof(float));
    for (size_t i = 0; i < n; i++) {
        float a = buf[4 * i + 3] / 255.0f;
        for (int k = 0; k < 3; k++) px[4 * i + k] = a > 0 ? buf[4 * i + k] / 255.0f / a : 0;
        px[4 * i + 3] = a;
    }
    free(buf);
    CGContextRelease(c);
    CGColorSpaceRelease(cs);
    CGImageRelease(im);
    CFRelease(src);
    return px;
}

static void save(NSString *path, const uint8_t *rgba, int size, bool png) {
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, rgba, (size_t) size * size * 4, NULL);
    CGImageRef im = CGImageCreate(size, size, 8, 32, 4 * size, cs, (uint32_t) (png ? kCGImageAlphaLast : kCGImageAlphaNoneSkipLast), dp, NULL, false, 0);
    CGImageDestinationRef d = CGImageDestinationCreateWithURL((__bridge CFURLRef) [NSURL fileURLWithPath:path], png ? CFSTR("public.png") : CFSTR("public.jpeg"), 1, NULL);
    CGImageDestinationAddImage(d, im, (__bridge CFDictionaryRef) @{ (id) kCGImageDestinationLossyCompressionQuality : @0.9 });
    if (!CGImageDestinationFinalize(d)) {
        fprintf(stderr, "can't write %s\n", path.UTF8String);
        exit(1);
    }
    CFRelease(d);
    CGImageRelease(im);
    CGDataProviderRelease(dp);
    CGColorSpaceRelease(cs);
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

// Normal, height and hollows as RGBA
static void write_relief(const float *shape, const float *around, int w, float depth, uint8_t *bytes) {
    int h = w;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            size_t i = (size_t) y * w + x;
            float dx = shape[y * w + (x + 1) % w] - shape[y * w + (x + w - 1) % w];
            float dy = shape[(y + 1) % h * w + x] - shape[(y + h - 1) % h * w + x];
            float nx = -dx * 0.5f * w * depth, ny = -dy * 0.5f * h * depth;
            float len = sqrtf(nx * nx + ny * ny + 1);
            float hollow = fminf(1, fmaxf(0, 1 + 2.2f * (shape[i] - around[i])));
            // Alpha stays above 0, or the color channels would be lost
            float v[4] = { nx / len * 0.5f + 0.5f, ny / len * 0.5f + 0.5f, shape[i], 0.2f + 0.8f * hollow };
            for (int k = 0; k < 4; k++) bytes[4 * i + k] = fminf(1, fmaxf(0, v[k])) * 255 + 0.5f;
        }
    }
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
static float scratches_at(float u, float v, int count, uint32_t seed) {
    float deepest = 0;
    for (int i = 0; i < count; i++) {
        float angle = 6.2832f * lattice(i, 1, 4096, 8, seed), length = 0.03f + 0.16f * powf(lattice(i, 2, 4096, 8, seed), 3);
        float dx = u - lattice(i, 3, 4096, 8, seed), dy = v - lattice(i, 4, 4096, 8, seed);
        dx -= roundf(dx), dy -= roundf(dy);
        float along = dx * cosf(angle) + dy * sinf(angle), across = dy * cosf(angle) - dx * sinf(angle) + 1.5f * along * along * (lattice(i, 5, 4096, 8, seed) - 0.5f);
        if (fabsf(along) > length || fabsf(across) > 0.002f) continue;
        float width = 0.0005f + 0.0008f * lattice(i, 6, 4096, 8, seed);
        deepest = fmaxf(deepest, (0.35f + 0.65f * lattice(i, 7, 4096, 8, seed)) * (1 - along * along / (length * length)) * (1 - smooth_between(0.3f * width, 1.3f * width, fabsf(across))));
    }
    return deepest;
}

// Red: light or dark, green: where rust begins, blue: pits
static float metal_at(float u, float v, float *rgb) {
    float brushed = 0.6f * value_noise(u, v, 6, 512, 11) + 0.4f * value_noise(u, v, 14, 900, 12);
    float stains = layered_noise(u, v, 5, 5, 5, 21), dents = value_noise(u, v, 9, 9, 31), pits = layered_noise(u, v, 60, 60, 3, 41);
    float scratch = scratches_at(u, v, 90, 51), rust = layered_noise(u, v, 4, 4, 7, 61);
    pits = smooth_between(0.74f, 0.88f, pits);
    rgb[0] = fminf(1, fmaxf(0, 0.5f + 0.30f * (brushed - 0.5f) + 0.55f * (stains - 0.5f) + 0.30f * scratch - 0.22f * pits));
    rgb[1] = smooth_between(0.25f, 0.75f, rust);
    rgb[2] = pits;
    return 0.6f + 0.35f * (dents - 0.5f) + 0.03f * brushed - 0.10f * scratch - 0.07f * pits;
}

static void draw_material(NSString *kind, float *px, float *height, int w) {
    dispatch_apply(w, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(size_t y) {
        for (int x = 0; x < w; x++) {
            size_t i = y * w + x;
            float u = (x + 0.5f) / w, v = (y + 0.5f) / w, h = 0.5f;
            if ([kind isEqual:@"=wood"]) {
                // Without a center, so that it can repeat
                h = wood_at(u, v, 0, 7, &px[4 * i]);
                float other[3], k = smooth_between(0.0f, 0.12f, fminf(u, 1 - u)) * smooth_between(0.0f, 0.12f, fminf(v, 1 - v));
                float h2 = wood_at(fmodf(u + 0.5f, 1), fmodf(v + 0.5f, 1), 0, 7, other);
                for (int c = 0; c < 3; c++) px[4 * i + c] = other[c] + (px[4 * i + c] - other[c]) * k;
                h = h2 + (h - h2) * k;
            } else if ([kind isEqual:@"=metal"]) {
                h = metal_at(u, v, &px[4 * i]);
            } else if ([kind isEqual:@"=door"]) {
                h = door_at(u, v, &px[4 * i]);
            } else {
                marble_at(u, v, &px[4 * i]);
                if ([kind isEqual:@"=fluted"]) {
                    // Eight round grooves with narrow strips between them
                    float t = (fmodf(8 * u, 1) - 0.5f) / 0.41f;
                    h = 0.95f - 0.85f * (fabsf(t) < 1 ? sqrtf(1 - t * t) : 0);
                    for (int c = 0; c < 3; c++) px[4 * i + c] *= 0.86f + 0.14f * h;
                }
            }
            px[4 * i + 3] = 1;
            if (height != NULL) height[i] = h;
        }
    });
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

static void make_photo(NSArray<NSString *> *f, NSString *dir, NSString *out, float mean[3]) {
    NSString *base = [dir stringByAppendingPathComponent:f.count > 8 ? f[8] : f[1]];
    float depth = [f[4] floatValue];
    bool blocks = f.count > 9 && [f[9] isEqual:@"blocks"], drawn = f.count > 8 && [f[8] hasPrefix:@"="];
    int w = COLOR_SIZE, h = COLOR_SIZE;
    size_t n = (size_t) w * h;
    float *px = drawn ? malloc(n * 4 * sizeof(float)) : load([base stringByAppendingString:@".jpg"], &w, &h, true);
    if (drawn) draw_material(f[8], px, NULL, w);
    if (blocks) build_blocks(px, NULL, w);
    float *channel = malloc(n * sizeof(float));
    uint8_t *bytes = malloc(n * 4);
    if (!drawn && [f[2] isEqual:@"masonry"]) scrub(px, w);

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
    save([NSString stringWithFormat:@"%@/%@.jpg", out, f[1]], bytes, w, false);
    free(px);
    free(channel);

    w = h = RELIEF_SIZE;
    n = (size_t) w * h;
    px = drawn ? malloc(n * 4 * sizeof(float)) : load([base stringByAppendingString:@".jpg"], &w, &h, true);
    float *map = drawn ? NULL : load([base stringByAppendingString:@"_disp.jpg"], &w, &h, false);
    float *fine = malloc(n * sizeof(float)), *height = malloc(n * sizeof(float));
    for (size_t i = 0; i < n; i++) {
        const float *p = &px[4 * i];
        fine[i] = 0.3f * p[0] + 0.59f * p[1] + 0.11f * p[2];
        height[i] = map != NULL ? map[4 * i] : [f[5] floatValue] * p[0] + [f[6] floatValue] * p[1] + [f[7] floatValue] * p[2];
    }
    if (blocks) build_blocks(px, height, w);
    if (drawn) draw_material(f[8], px, height, w);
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
    float *shape = blurred(height, w, map != NULL || drawn ? 1 : [f[2] isEqual:@"natural"] ? 3 : 2);
    for (size_t i = 0; i < n && !drawn; i++) shape[i] += (map != NULL ? 0.08f : [f[2] isEqual:@"natural"] ? 0.12f : 0.25f) * fine[i];
    float *around = blurred(shape, w, w / 60);

    write_relief(shape, around, w, depth, bytes);
    save([NSString stringWithFormat:@"%@/%@_relevo.png", out, f[1]], bytes, w, true);
    free(px), free(map), free(fine), free(fine_low), free(height), free(shape), free(around), free(bytes);
}

// Writes an image no larger than this
static void copy_image(NSString *from, NSString *to, int max_size) {
    NSFileManager *fm = NSFileManager.defaultManager;
    [fm createDirectoryAtPath:to.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil];
    [fm removeItemAtPath:to error:nil];
    CGImageSourceRef src = CGImageSourceCreateWithURL((__bridge CFURLRef) [NSURL fileURLWithPath:from], NULL);
    NSDictionary *info = src != NULL ? CFBridgingRelease(CGImageSourceCopyPropertiesAtIndex(src, 0, NULL)) : nil;
    if (MAX([info[(id) kCGImagePropertyPixelWidth] intValue], [info[(id) kCGImagePropertyPixelHeight] intValue]) <= max_size) {
        [fm copyItemAtPath:from toPath:to error:nil];
    } else {
        NSDictionary *options = @{ (id) kCGImageSourceCreateThumbnailFromImageAlways : @YES, (id) kCGImageSourceThumbnailMaxPixelSize : @(max_size) };
        CGImageRef im = CGImageSourceCreateThumbnailAtIndex(src, 0, (__bridge CFDictionaryRef) options);
        CGImageDestinationRef d = CGImageDestinationCreateWithURL((__bridge CFURLRef) [NSURL fileURLWithPath:to], CFSTR("public.png"), 1, NULL);
        CGImageDestinationAddImage(d, im, NULL);
        CGImageDestinationFinalize(d);
        CFRelease(d);
        CGImageRelease(im);
    }
    if (src != NULL) CFRelease(src);
}

// The original skies are 248x248 with 32x32 tiles, each sharing its last row and column with the next
static void cut_sky(NSString *from, NSString *out) {
    int w = 0, h = 0;
    float *px = load(from, &w, &h, true);
    int size = w * 32 / 248;
    NSString *dir = [out stringByAppendingPathComponent:@"textures/skybox_tiles"];
    [NSFileManager.defaultManager createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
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
        save([NSString stringWithFormat:@"%@/%@.%d.rgba16.jpg", dir, from.lastPathComponent.stringByDeletingPathExtension, tile / 8 * 10 + tile % 8],
             bytes, size, false);
    }
    free(bytes);
    free(px);
}

// Makes the relief of an image from its light and dark places. Returns whether parts of it are cut out.
static bool make_own(NSString *path, NSString *to, float depth) {
    int w = OWN_SIZE, h = OWN_SIZE;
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
    shape = blurred(height, w, 2);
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

static void draw_box(NSString *to, NSString *relief, float depth) {
    int w = 1024;
    float *height = malloc((size_t) w * w * sizeof(float));
    uint8_t *bytes = malloc((size_t) w * w * 4);
    dispatch_apply(w, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(size_t y) {
        for (int x = 0; x < w; x++) {
            float rgb[3];
            height[y * w + x] = box_at((x + 0.5f) / w, (y + 0.5f) / w, rgb);
            for (int k = 0; k < 3; k++) bytes[4 * (y * w + x) + k] = fminf(1, fmaxf(0, rgb[k])) * 255 + 0.5f;
            bytes[4 * (y * w + x) + 3] = 255;
        }
    });
    [NSFileManager.defaultManager createDirectoryAtPath:to.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil];
    save(to, bytes, w, true);
    float *shape = blurred(height, w, 2), *around = blurred(shape, w, 12);
    write_relief(shape, around, w, depth, bytes);
    save(relief, bytes, w, true);
    free(height), free(bytes), free(shape), free(around);
}

// Multiplies an image of the pack with the light and dark places of a photo that is already in it
static void lay_on(NSString *path, NSString *photo, float amount) {
    int w = 1024;
    float *px = load(path, &w, &w, true), *grain = load(photo, &w, &w, true);
    uint8_t *bytes = malloc((size_t) w * w * 4);
    double mean = 0;
    for (int i = 0; i < w * w; i++) mean += grain[4 * i] = 0.3f * grain[4 * i] + 0.59f * grain[4 * i + 1] + 0.11f * grain[4 * i + 2];
    mean /= w * w;
    for (int i = 0; i < w * w; i++) {
        float k = powf(fminf(1.7f, fmaxf(0.25f, grain[4 * i] / mean)), amount);
        for (int c = 0; c < 3; c++) bytes[4 * i + c] = fminf(1, px[4 * i + c] * k) * 255 + 0.5f;
        bytes[4 * i + 3] = px[4 * i + 3] * 255 + 0.5f;
    }
    save(path, bytes, w, true);
    free(px), free(grain), free(bytes);
}

// Adds the grain of wood to the red and orange places of an image, 256 units high like the large doors
static void add_grain(NSArray<NSString *> *f, NSString *root) {
    int w = COLOR_SIZE;
    NSString *path = [NSString stringWithFormat:@"%@/%@.png", root, f[0]];
    float *px = load(path, &w, &w, true), strength = [f[2] floatValue];
    uint8_t *bytes = malloc((size_t) w * w * 4);
    dispatch_apply(w, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(size_t y) {
        for (int x = 0; x < w; x++) {
            float *p = &px[4 * (y * w + x)], wood[3];
            wood_at(0.6f * x / w, (float) y / w, 0.3f, (uint32_t) f[0].hash % 1000, wood);
            float orange = p[0] > 0.02f ? 1 - smooth_between(0.5f, 0.68f, p[1] / p[0]) : 0;
            float grain = 1 + orange * strength * (wood[0] / 0.72f - 1);
            for (int k = 0; k < 3; k++) bytes[4 * (y * w + x) + k] = fminf(1, p[k] * grain) * 255 + 0.5f;
            bytes[4 * (y * w + x) + 3] = p[3] * 255 + 0.5f;
        }
    });
    save(path, bytes, w, true);
    free(px), free(bytes);
}

// The original image without visible pixels
static void enlarge(NSArray<NSString *> *f, NSString *root) {
    int w = 512;
    float *px = load([f[0] stringByAppendingString:@".png"], &w, &w, true), *channel = malloc((size_t) w * w * sizeof(float));
    uint8_t *bytes = malloc((size_t) w * w * 4);
    for (int k = 0; k < 4; k++) {
        for (int i = 0; i < w * w; i++) channel[i] = px[4 * i + k];
        float *soft = blurred(channel, w, [f[2] intValue]);
        for (int i = 0; i < w * w; i++) bytes[4 * i + k] = fminf(1, fmaxf(0, soft[i])) * 255 + 0.5f;
        free(soft);
    }
    NSString *to = [NSString stringWithFormat:@"%@/%@.png", root, f[0]];
    [NSFileManager.defaultManager createDirectoryAtPath:to.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil];
    save(to, bytes, w, true);
    free(px), free(channel), free(bytes);
}

// The original is not quite empty around the cloud, which shows as a square in the sky
static void draw_cloud(NSArray<NSString *> *f, NSString *root) {
    int w = 512;
    float *px = load([f[0] stringByAppendingString:@".png"], &w, &w, true), *channel = malloc((size_t) w * w * sizeof(float));
    uint8_t *bytes = malloc((size_t) w * w * 4);
    for (int i = 0; i < w * w; i++) channel[i] = px[4 * i + 3];
    float *alpha = blurred(channel, w, [f[2] intValue]);
    for (int i = 0; i < w * w; i++) channel[i] = px[4 * i] * px[4 * i + 3];
    float *light = blurred(channel, w, [f[2] intValue]);
    for (int i = 0; i < w * w; i++) {
        float u = (i % w + 0.5f) / w, v = (i / w + 0.5f) / w, border = fminf(fminf(u, 1 - u), fminf(v, 1 - v));
        float puffs = layered_noise(u, v, 7, 7, 5, 97) - 0.5f;
        float a = alpha[i] * smooth_between(0.0f, 0.12f, border);
        a = smooth_between(0.10f, 0.80f, a + 0.9f * puffs * (1 - a) * smooth_between(0.04f, 0.3f, a));
        float c = fminf(1, light[i] / fmaxf(alpha[i], 0.05f) + 0.25f * puffs);
        for (int k = 0; k < 3; k++) bytes[4 * i + k] = fmaxf(c, 0.75f) * 255 + 0.5f;
        bytes[4 * i + 3] = a * 240 + 0.5f;
    }
    NSString *to = [NSString stringWithFormat:@"%@/%@.png", root, f[0]];
    [NSFileManager.defaultManager createDirectoryAtPath:to.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil];
    save(to, bytes, w, true);
    free(px), free(channel), free(alpha), free(light), free(bytes);
}

// A letter of the small font with the shape of the original, but drawn with lines instead of pixels. "=" rounds the pixels.
static void draw_glyph(NSArray<NSString *> *f, NSString *root) {
    enum { SIZE = 256 };
    int w = 0, h = 0;
    float *px = load([f[0] stringByAppendingString:@".png"], &w, &h, true);
    uint8_t *bytes = calloc(SIZE * SIZE, 4);
    memset(bytes, 255, SIZE * SIZE * 4);
    if ([f[2] isEqual:@"="]) {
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
    } else if ([f[2] isEqual:@"star"] || [f[2] isEqual:@"coin"]) {
        for (int i = 0; i < SIZE * SIZE; i++) {
            float x = (i % SIZE + 0.5f) / SIZE * 8 - 3.5f, y = (i / SIZE + 0.5f) / SIZE * 8 - 4.2f, inside; // In pixels of the original
            if ([f[2] isEqual:@"star"]) {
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
        enum { MAX = 64 };
        CGPoint at[MAX], from[MAX];
        bool ink[MAX] = { false }, joined[MAX][MAX] = { { false } }, block[MAX] = { false };
        for (int i = 0; i < w * h; i++) {
            ink[i] = px[4 * i + 3] > 0.5f;
            at[i] = from[i] = CGPointMake(i % w + 0.5, i / w + 0.5);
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
            CGPoint next[MAX];
            memcpy(next, at, sizeof(at));
            for (int i = 0; i < w * h; i++) {
                int count = 0;
                CGPoint sum = CGPointZero;
                for (int j = 0; j < w * h; j++) {
                    if (joined[i][j]) count++, sum.x += at[j].x, sum.y += at[j].y;
                }
                if (count == 2 && !block[i]) {
                    float x = (at[i].x + sum.x / 2) / 2 - from[i].x, y = (at[i].y + sum.y / 2) / 2 - from[i].y, far = fmaxf(hypotf(x, y) / 0.3f, 1);
                    next[i] = CGPointMake(from[i].x + x / far, from[i].y + y / far);
                }
            }
            memcpy(at, next, sizeof(at));
        }
        CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        uint8_t *drawn = calloc(SIZE * SIZE, 4);
        CGContextRef c = CGBitmapContextCreate(drawn, SIZE, SIZE, 8, 4 * SIZE, cs, (uint32_t) kCGImageAlphaPremultipliedLast);
        CGContextTranslateCTM(c, 0, SIZE);
        CGContextScaleCTM(c, SIZE / (float) w, -SIZE / (float) h);
        CGContextSetRGBStrokeColor(c, 1, 1, 1, 1);
        CGContextSetRGBFillColor(c, 1, 1, 1, 1);
        CGContextSetLineCap(c, kCGLineCapRound);
        CGContextSetLineJoin(c, kCGLineJoinRound);
        CGContextSetLineWidth(c, 1.0);
        for (int i = 0; i < w * h; i++) {
            int others[MAX], count = 0;
            for (int j = 0; j < w * h; j++) {
                if (joined[i][j]) others[count++] = j;
            }
            if (!ink[i]) continue;
            if (count == 2 && !block[i]) {
                // A curve between the middles of both lines
                CGPoint a = at[others[0]], b = at[others[1]];
                CGContextMoveToPoint(c, (a.x + at[i].x) / 2, (a.y + at[i].y) / 2);
                CGContextAddQuadCurveToPoint(c, at[i].x, at[i].y, (b.x + at[i].x) / 2, (b.y + at[i].y) / 2);
            } else {
                CGContextMoveToPoint(c, at[i].x, at[i].y);
                CGContextAddLineToPoint(c, at[i].x, at[i].y);
                for (int j = 0; j < count; j++) {
                    CGContextMoveToPoint(c, at[i].x, at[i].y);
                    CGContextAddLineToPoint(c, (at[others[j]].x + at[i].x) / 2, (at[others[j]].y + at[i].y) / 2);
                }
            }
            CGContextStrokePath(c);
            if (block[i] && i + w + 1 < w * h && i % w < w - 1 && block[i + 1] && block[i + w] && block[i + w + 1]) {
                CGContextFillRect(c, CGRectMake(at[i].x, at[i].y, 1, 1));
            }
        }
        for (int i = 0; i < SIZE * SIZE; i++) bytes[4 * i + 3] = drawn[4 * i + 3];
        CGContextRelease(c);
        CGColorSpaceRelease(cs);
        free(drawn);
    }
    NSString *to = [NSString stringWithFormat:@"%@/%@.png", root, f[0]];
    [NSFileManager.defaultManager createDirectoryAtPath:to.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil];
    save(to, bytes, SIZE, true);
    free(px), free(bytes);
}

// White lines through the points, with the curves of a Catmull-Rom spline
static void draw_strokes(NSArray<NSString *> *f, NSString *root) {
    int w = 0, h = 0;
    const int scale = 16;
    free(load([f[0] stringByAppendingString:@".png"], &w, &h, true));
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef c = CGBitmapContextCreate(NULL, w * scale, h * scale, 8, 0, cs, (uint32_t) kCGImageAlphaPremultipliedLast);
    CGContextTranslateCTM(c, 0, h * scale);
    CGContextScaleCTM(c, scale, -scale);
    CGContextSetRGBStrokeColor(c, 1, 1, 1, 1);
    CGContextSetLineWidth(c, [f[2] doubleValue]);
    CGContextSetLineCap(c, kCGLineCapRound);
    CGContextSetLineJoin(c, kCGLineJoinRound);
    CGPoint p[64];
    int n = 0;
    for (NSUInteger i = 3; i <= f.count; i++) {
        double x, y;
        if (i < f.count && n < 64 && sscanf(f[i].UTF8String, "%lf,%lf", &x, &y) == 2) {
            p[n++] = CGPointMake(x, y);
            continue;
        }
        for (int j = 0; j + 1 < n; j++) {
            CGPoint a = p[MAX(j - 1, 0)], b = p[j], d = p[j + 1], e = p[MIN(j + 2, n - 1)];
            if (j == 0) CGContextMoveToPoint(c, b.x, b.y);
            CGContextAddCurveToPoint(c, b.x + (d.x - a.x) / 6, b.y + (d.y - a.y) / 6, d.x - (e.x - b.x) / 6, d.y - (e.y - b.y) / 6, d.x, d.y);
        }
        CGContextStrokePath(c);
        n = 0;
    }
    NSString *to = [NSString stringWithFormat:@"%@/%@.png", root, f[0]];
    [NSFileManager.defaultManager createDirectoryAtPath:to.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil];
    CGImageRef im = CGBitmapContextCreateImage(c);
    CGImageDestinationRef d = CGImageDestinationCreateWithURL((__bridge CFURLRef) [NSURL fileURLWithPath:to], CFSTR("public.png"), 1, NULL);
    CGImageDestinationAddImage(d, im, NULL);
    CGImageDestinationFinalize(d);
    CFRelease(d);
    CGImageRelease(im);
    CGContextRelease(c);
    CGColorSpaceRelease(cs);
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc != 4 && argc != 5) {
            fprintf(stderr, "usage: make_texture_pack RECIPE PHOTO_DIR OUTPUT_DIR [IMAGE_DIR]\n");
            return 1;
        }
        NSString *recipe = [NSString stringWithContentsOfFile:@(argv[1]) encoding:NSUTF8StringEncoding error:nil];
        NSString *photo_dir = @(argv[2]), *out = [@(argv[3]) stringByAppendingPathComponent:@"materiais"];
        NSMutableArray<NSArray<NSString *> *> *photos = [NSMutableArray array], *jobs = [NSMutableArray array], *owned = [NSMutableArray array], *drawn = [NSMutableArray array];
        for (NSString *line in [recipe componentsSeparatedByString:@"\n"]) {
            NSArray *f = [[line componentsSeparatedByCharactersInSet:NSCharacterSet.whitespaceCharacterSet]
                filteredArrayUsingPredicate:[NSPredicate predicateWithFormat:@"length > 0"]];
            if ([line hasPrefix:@"#"] || f.count < 3) continue;
            [([f[1] isEqual:@"own"] ? owned : [@[ @"strokes", @"grain", @"smooth", @"cloud", @"glyph" ] containsObject:f[1]] ? drawn : [f[0] isEqual:@"photo"] ? photos : jobs) addObject:f];
        }
        [NSFileManager.defaultManager createDirectoryAtPath:out withIntermediateDirectories:YES attributes:nil error:nil];
        float(*means)[3] = calloc(photos.count, sizeof(*means));
        dispatch_apply(photos.count, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(size_t i) {
            @autoreleasepool {
                make_photo(photos[i], photo_dir, out, means[i]);
            }
        });

        NSMutableDictionary<NSString *, NSNumber *> *index = [NSMutableDictionary dictionary];
        NSMutableString *text = [NSMutableString string];
        for (NSUInteger i = 0; i < photos.count; i++) {
            index[photos[i][1]] = @(i);
            [text appendFormat:@"photo %@ %@ %@ %@", photos[i][1], photos[i][2], photos[i][3], photos[i][4]];
            [text appendString:photos[i].count > 11 ? [NSString stringWithFormat:@" %@ %@\n", photos[i][10], photos[i][11]] : @"\n"];
        }
        for (NSArray<NSString *> *f in jobs) {
            int w = 0, h = 0;
            NSString *original = [[f[0] componentsSeparatedByString:@"#"][0] stringByAppendingString:@".png"];
            if ([original hasPrefix:@"modelos/"]) {
                if (argc < 5) continue;
                original = [@(argv[4]) stringByAppendingPathComponent:original];
            }
            float *px = load(original, &w, &h, true);
            bool railing = [f[1] isEqual:@"railing"], grass = railing || [f[1] isEqual:@"grass"], detail = [f[1] isEqual:@"detail"];
            double sum[2][4] = { { 0 } };
            for (int i = 0; i < w * h; i++) {
                const float *p = &px[4 * i];
                int part = railing ? i / w >= h * 5 / 32 : grass && p[1] <= p[0] * 1.15f;
                for (int k = 0; k < 3; k++) sum[part][k] += p[k] * p[3];
                sum[part][3] += p[3];
            }
            free(px);
            NSNumber *first = index[f[2]];
            float scale = first != nil && photos[first.intValue].count > 9 && [photos[first.intValue][9] isEqual:@"blocks"] ? 64 : 32;
            [text appendFormat:@"%@ %@ %g %g", f[0], railing ? @"grass" : f[1], w / scale, h / scale];
            for (int part = 0; part < (grass ? 2 : 1); part++) {
                NSNumber *photo = index[f[part == 0 ? 2 : 4]];
                if (photo == nil) {
                    fprintf(stderr, "unknown photo for %s\n", f[0].UTF8String);
                    return 1;
                }
                const float *mean = means[photo.intValue];
                [text appendFormat:@" %d", photo.intValue];
                float m[3], grey = 0;
                for (int k = 0; k < 3; k++) {
                    m[k] = sum[part][k] / fmax(sum[part][3], 1);
                    grey += m[k] * (float[]) { 0.3f, 0.59f, 0.11f }[k];
                }
                float tint[3];
                bool green = m[1] > m[0] * 1.15f && m[1] > m[2] * 1.15f;
                if (green) {
                    // Real grass is a little more yellow and darker than in the game
                    m[0] = 0.5f * m[0] + 0.5f * m[1] * 0.62f, m[2] = 0.4f * m[2] + 0.6f * m[1] * 0.26f;
                    grey = 0.3f * m[0] + 0.59f * m[1] + 0.11f * m[2];
                    for (int k = 0; k < 3; k++) m[k] *= fminf(1, 0.5f / grey);
                    grey = fminf(grey, 0.5f);
                }
                for (int k = 0; k < 3; k++) {
                    // As colorful as the original, but never quite white
                    float target = fminf(0.92f, fmaxf(0.01f, grey + (m[k] - grey) * (green ? 0.95f : 1)));
                    tint[k] = detail ? 1 / mean[k] : powf(target / mean[k], [f[3] floatValue]);
                }
                for (int k = 0; k < 3; k++) {
                    // The photos of grass have hardly any blue, so more of it would make blue spots
                    if (green && !detail && k == 2) tint[2] = fminf(tint[2], 1.3f * fminf(tint[0], tint[1]));
                    [text appendFormat:@" %.3f", tint[k]];
                }
            }
            [text appendString:@"\n"];
        }
        if (argc == 5) {
            NSString *images = @(argv[4]), *root = @(argv[3]);
            NSMutableSet<NSString *> *used = [NSMutableSet set];
            for (NSArray<NSString *> *f in jobs) [used addObject:f[0]];
            NSMutableArray<NSString *> *names = [NSMutableArray array];
            for (NSString *path in [NSFileManager.defaultManager enumeratorAtPath:images]) {
                NSString *name = path.stringByDeletingPathExtension;
                bool sky = [path hasPrefix:@"textures/skyboxes/"];
                bool known = sky || [path hasPrefix:@"modelos/"] || [NSFileManager.defaultManager fileExistsAtPath:path];
                if ([path hasSuffix:@".png"] && known && ![used containsObject:name]) [names addObject:name];
            }
            dispatch_queue_t queue = dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0);
            dispatch_apply(names.count, queue, ^(size_t i) {
                @autoreleasepool {
                    NSString *from = [[images stringByAppendingPathComponent:names[i]] stringByAppendingString:@".png"];
                    if ([names[i] hasPrefix:@"textures/skyboxes/"]) {
                        cut_sky(from, root);
                    } else {
                        copy_image(from, [[root stringByAppendingPathComponent:names[i]] stringByAppendingString:@".png"], 1024);
                    }
                }
            });
            bool *cutout = calloc(owned.count + 1, sizeof(bool));
            dispatch_apply(owned.count, queue, ^(size_t i) {
                @autoreleasepool {
                    NSString *name = owned[i][0], *flat = [name stringByReplacingOccurrencesOfString:@"/" withString:@"_"];
                    NSString *from = [[images stringByAppendingPathComponent:name] stringByAppendingString:@".png"];
                    NSString *copy = [NSString stringWithFormat:@"%@/%@.png", root, name];
                    NSUInteger on = [owned[i] indexOfObject:@"on"];
                    if ([owned[i] containsObject:@"draw"]) {
                        draw_box(copy, [NSString stringWithFormat:@"%@/%@_relevo.png", out, flat], [owned[i][2] floatValue]);
                        return;
                    }
                    if (![NSFileManager.defaultManager fileExistsAtPath:from]) {
                        enlarge(@[ name, @"smooth", @"5" ], root);
                        from = copy;
                    }
                    if (on != NSNotFound) {
                        lay_on(copy, [NSString stringWithFormat:@"%@/%@.jpg", out, owned[i][on + 1]], [owned[i][on + 2] floatValue]);
                        from = copy;
                    }
                    cutout[i] = make_own(from,
                                         [NSString stringWithFormat:@"%@/%@_relevo.png", out, flat], [owned[i][2] floatValue]);
                }
            });
            for (NSUInteger i = 0; i < owned.count; i++) {
                NSUInteger metal = [owned[i] indexOfObject:@"metal"];
                [text appendFormat:@"%@ %@ %@", owned[i][0], cutout[i] ? @"cutout" : @"own", owned[i][2]];
                [text appendString:metal == NSNotFound ? @"\n" : [NSString stringWithFormat:@" %@ %@ %d\n", owned[i][metal + 1], owned[i][metal + 2], [owned[i].lastObject isEqual:@"cool"]]];
            }
            printf("%d images, %d with relief\n", (int) names.count, (int) owned.count);
        }
        for (NSArray<NSString *> *f in drawn) {
            if ([f[1] isEqual:@"smooth"]) {
                enlarge(f, @(argv[3]));
            } else if ([f[1] isEqual:@"cloud"]) {
                draw_cloud(f, @(argv[3]));
            } else if ([f[1] isEqual:@"glyph"]) {
                draw_glyph(f, @(argv[3]));
            } else if ([f[1] isEqual:@"strokes"]) {
                draw_strokes(f, @(argv[3]));
            } else if (argc == 5) {
                add_grain(f, @(argv[3]));
            }
        }
        [text writeToFile:[@(argv[3]) stringByAppendingPathComponent:@"materiais.txt"]
               atomically:YES encoding:NSUTF8StringEncoding error:nil];
        printf("%d photos, %d textures\n", (int) photos.count, (int) jobs.count);
    }
    return 0;
}
