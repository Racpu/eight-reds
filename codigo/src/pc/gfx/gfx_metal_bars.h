// Gratings, grilles and chains. The original has flat images with holes. Here each bar is as thick as it is wide, and round:
// a map made from the image says how far each place is from the edge of a bar and how thick the bar is there, and the
// fragment shader follows the line of sight through it, between the two sides of a box around each triangle.

#define BARS_MAP_SIZE 256
#define BARS_PAD 64
#define BARS_THICKEST 0.15f // Half of what is wider than this is as thick as this part of the image

// Must match struct Bars in shader_source
struct BarsUniforms {
    float near, far, tan_half_fov, aspect;
    float size[2];   // Of the map
    float thickest;  // Half of the thickest bar, in pixels of the map
    float pixel;     // How much one is at a distance of 1
    float samples, bias;
};

static NSString *const bars_source = @R"MSL(
struct Bars {
    float near, far, tan_half_fov, aspect;
    float2 size;
    float thickest, pixel, samples, bias;
};
struct BarsPixel {
    float4 color [[color(0)]];
    float depth [[depth(greater)]]; // Than that of the box, so that what is behind something else is skipped
    uint mask [[sample_mask]];
};
struct Bar {
    float3 at, normal, side; // The side of the plane that is seen
    float2 uv;
    float cover, along;
};

// Goes from where the line of sight enters the box to the first bar. Something that it just misses covers a part of the pixel.
static Bar find_bar(texture2d<float> map, sampler s, constant Bars &b, float3 enter, float2 uv, float3 camera, float3 p0, float3 p1, float3 p2,
                    float3 n, float3 gu, float3 gv, float scale, float thick) {
    Bar bar;
    float from = length(enter - camera), z = dot(enter - p0, n);
    float3 dir = (enter - camera) / max(from, 0.001);
    float dz = dot(dir, n), end = dz > 1e-5 ? (thick - z) / dz : dz < -1e-5 ? (-thick - z) / dz : 1e6;
    float3 corners[3] = { p0, p1, p2 };
    for (int i = 0; i < 3; i++) {
        float3 out = cross(corners[(i + 1) % 3] - corners[i], n);
        float rate = dot(dir, out);
        if (rate > 0.0) {
            end = min(end, dot(corners[i] - enter, out) / rate);
        }
    }
    end = max(end, 0.0);
    float2 change = float2(dot(gu, dir), dot(gv, dir));
    float lod = max(log2(b.pixel * from / scale) - 0.3, 0.0), up = thick / b.thickest;
    float t = 0.0, best = 1e6, best_t = 0.0, least = max(0.04 * thick, end / 28.0);
    bool hit = false;
    for (int i = 0; i < 30; i++) {
        float2 m = map.sample(s, uv + change * t, level(lod)).rg;
        float height = abs(z + dz * t) - m.g * up, gap = m.r > 0.0 ? max(m.r * scale, height) : height;
        if (gap <= 0.02 * thick) {
            hit = true;
            break;
        }
        float missed = gap / (b.pixel * (from + t));
        if (missed < best) {
            best = missed, best_t = t;
        }
        if (t >= end) {
            break;
        }
        t = min(t + max(gap * 0.9, least), end);
    }
    bar.cover = hit ? 1.0 : saturate(1.0 - best);
    t = hit ? t : best_t;
    bar.along = from + t;
    bar.at = enter + dir * t;
    bar.uv = uv + change * t;
    bar.side = dz > 0.0 ? -n : n;

    // How the thickness changes around there gives the direction of the surface
    float wide = exp2(lod);
    float2 e = wide / b.size;
    float2 right = map.sample(s, bar.uv + float2(e.x, 0.0), level(lod)).rg, left = map.sample(s, bar.uv - float2(e.x, 0.0), level(lod)).rg;
    float2 below = map.sample(s, bar.uv + float2(0.0, e.y), level(lod)).rg, above = map.sample(s, bar.uv - float2(0.0, e.y), level(lod)).rg;
    float2 slope = float2(right.g - left.g, below.g - above.g) * 0.5 * up / e, inward = -float2(right.r - left.r, below.r - above.r) * 0.5 / wide;
    float over = z + dz * t;
    bar.normal = normalize(n * (abs(over) < 0.05 * thick ? 0.2 * dot(n, bar.side) : sign(over)) - gu * slope.x - gv * slope.y);
    if (dot(bar.normal, dir) > 0.0) {
        bar.normal = normalize(bar.normal - dir * (dot(bar.normal, dir) + 0.02));
    }
    // The image is dark or empty at the very edge
    float distance = map.sample(s, bar.uv, level(lod)).r;
    bar.uv += inward * max(distance + 2.0, 0.0) / b.size;
    return bar;
}
)MSL";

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
static id<MTLTexture> make_bars_map(id<MTLTexture> image, int wrap_s, int wrap_t, float *thickest) {
    NSUInteger level = 0;
    while (MAX(image.width, image.height) >> level > BARS_MAP_SIZE && level + 1 < image.mipmapLevelCount) {
        level++;
    }
    const int w = (int) MAX(image.width >> level, 1), h = (int) MAX(image.height >> level, 1), W = w + 2 * BARS_PAD, H = h + 2 * BARS_PAD;
    if (w > BARS_MAP_SIZE || h > BARS_MAP_SIZE) {
        return nil;
    }
    id<MTLBuffer> pixels = [mtl.device newBufferWithLength:4 * w * h options:MTLResourceStorageModeShared];
    id<MTLCommandBuffer> commands = [mtl.queue commandBuffer];
    id<MTLBlitCommandEncoder> blit = [commands blitCommandEncoder];
    [blit copyFromTexture:image sourceSlice:0 sourceLevel:level sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(w, h, 1)
                 toBuffer:pixels destinationOffset:0 destinationBytesPerRow:4 * w destinationBytesPerImage:4 * w * h];
    [blit endEncoding];
    [commands commit];
    [commands waitUntilCompleted];

    // Continued beyond the borders in the way the image repeats
    const uint8_t *rgba = pixels.contents;
    float *inside = malloc(W * H * sizeof(float)), *outside = malloc(W * H * sizeof(float)), *thick = calloc(W * H, sizeof(float));
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            bool solid = rgba[4 * (bars_place(y - BARS_PAD, h, wrap_t) * w + bars_place(x - BARS_PAD, w, wrap_s)) + 3] >= 128;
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
    const float limit = BARS_THICKEST * MAX(w, h);
    for (int y = 1; y < H - 1; y++) {
        for (int x = 1; x < W - 1; x++) {
            const float *p = &inside[y * W + x], d = *p;
            if (d <= 0.0f || (p[1] > d && p[-1] <= d) || (p[-1] > d && p[1] <= d) || (p[W] > d && p[-W] <= d) || (p[-W] > d && p[W] <= d)) {
                continue; // Not in the middle
            }
            float r = fminf(d, limit);
            int reach = (int) ceilf(d);
            for (int j = MAX(y - reach, 0); j <= MIN(y + reach, H - 1); j++) {
                for (int i = MAX(x - reach, 0); i <= MIN(x + reach, W - 1); i++) {
                    if ((i - x) * (i - x) + (j - y) * (j - y) <= (d + 0.5f) * (d + 0.5f)) {
                        thick[j * W + i] = fmaxf(thick[j * W + i], r);
                    }
                }
            }
        }
    }
    _Float16 *map = malloc(2 * w * h * sizeof(*map));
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

    MTLTextureDescriptor *desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRG16Float width:w height:h mipmapped:YES];
    desc.usage = MTLTextureUsageShaderRead;
    id<MTLTexture> texture = [mtl.device newTextureWithDescriptor:desc];
    [texture replaceRegion:MTLRegionMake2D(0, 0, w, h) mipmapLevel:0 withBytes:map bytesPerRow:2 * w * sizeof(*map)];
    free(map);
    if (texture.mipmapLevelCount > 1) {
        commands = [mtl.queue commandBuffer];
        blit = [commands blitCommandEncoder];
        [blit generateMipmapsForTexture:texture];
        [blit endEncoding];
        [commands commit]; // Before the frame that uses it
    }
    return texture;
}
