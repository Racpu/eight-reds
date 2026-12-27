// Clouds that move with the wind, over the picture that the original has for a sky. Included in gfx_metal.m.

struct SkyUniforms {
    float tan_half_fov, aspect, center, storm;
    float axes[3][4]; // Of the world, with z away from the camera
    float sun[4], top[4], horizon[4], cloud[4]; // Opacity of the new sky and how much of it is clouds are in the last ones
    float haze[4];
    float travel[2], low, high; // Between these heights in the picture the new sky begins
    float snow, time, picture, night; // Picture: 1 if the clouds are those of the picture
    float under[4], add[4], disc[4], moon[4]; // How much stays of the picture is in the second one
};

static NSString *const sky_source = @R"MSL(
struct Sky {
    float tan_half_fov, aspect, center, storm;
    float4 axes[3], sun, top, horizon, cloud, haze;
    float2 travel;
    float low, high, snow, time, picture, night;
    float4 under, add, disc, moon;
};
struct SkyVaryings {
    float4 position [[position]];
    float2 at;
};
vertex SkyVaryings sky_vertex(uint id [[vertex_id]]) {
    float2 at = float2(id == 1 ? 3.0 : -1.0, id == 2 ? 3.0 : -1.0);
    return { float4(at, 0.5, 1.0), at };
}

static float puffs(float2 q, float footprint, float time, int octaves) {
    float sum = 0.0, size = 0.52, scale = 1.0;
    for (int i = 0; i < octaves; i++) {
        sum += size * water_noise(q + time * 0.012 * scale).x * saturate(1.6 - footprint * scale * 2.2);
        q = float2(q.x * 1.62 + q.y * 1.22, q.y * 1.62 - q.x * 1.22) + 17.3;
        scale *= 2.03;
        size *= 0.52;
    }
    return 0.5 + 0.5 * sum;
}

struct SkyLook {
    float3 d;
    float2 q;
    float p, footprint, up;
};
static SkyLook look_at_sky(SkyVaryings in, constant Sky &s) {
    SkyLook l;
    float3 view = float3(in.at.x * s.tan_half_fov * s.aspect, in.at.y * s.tan_half_fov, 1.0);
    l.d = normalize(float3(dot(view, s.axes[0].xyz), dot(view, s.axes[1].xyz), dot(view, s.axes[2].xyz)));
    l.p = s.center + in.at.y;
    l.up = max(l.d.y + 0.15, 0.05);
    l.q = l.d.xz / l.up * 1.5 - s.travel;
    l.footprint = max(length(dfdx(l.q)), length(dfdy(l.q)));
    return l;
}

// Near the horizon things keep their place in the picture, which doesn't move quite like the rest
static float3 beside(SkyLook l, float3 body, constant Sky &s) {
    float low = 1.0 - smoothstep(0.30, 0.55, body.y);
    return normalize(float3(l.d.x, mix(l.d.y, l.p * s.tan_half_fov * length(l.d.xz), low), l.d.z));
}
static float stars(float3 d, float time) {
    // On the sides of a cube, so that they are equally close everywhere
    float3 a = abs(d);
    float2 q = a.y > a.x && a.y > a.z ? d.xz / a.y : a.x > a.z ? d.yz / a.x + 7.0 : d.xy / a.z + 15.0;
    float sum = 0.0;
    for (int i = 0; i < 2; i++) {
        float2 p = q * (i == 0 ? 26.0 : 55.0), cell = floor(p), f = p - cell;
        float chance = water_hash(cell + 3.0), size = water_hash(cell + 91.0);
        float2 at = 0.2 + 0.6 * float2(water_hash(cell + 17.0), water_hash(cell + 47.0));
        float width = max((i == 0 ? 0.045 : 0.06) * (0.7 + 0.6 * size), length(fwidth(d)) * (i == 0 ? 20.0 : 42.0));
        float twinkle = 0.75 + 0.25 * sin(time * (1.5 + 3.0 * size) + size * 40.0);
        sum += step(i == 0 ? 0.62 : 0.55, chance) * smoothstep(width, 0.0, length(f - at)) * (i == 0 ? 0.45 + 0.6 * size : 0.35) * twinkle;
    }
    return sum;
}
// The moon and how much of the sky it covers
static float4 moon_at(float3 d, float3 moon) {
    float3 right = normalize(cross(float3(0.0, 1.0, 0.0), moon)), up = cross(moon, right);
    float2 q = float2(dot(d, right), dot(d, up)) / 0.044;
    float r = length(q);
    if (r > 1.1 || dot(d, moon) < 0.0) {
        return float4(0.0);
    }
    float seas = smoothstep(-0.15, 0.45, water_noise(q * 1.5 + 4.3).x + 0.45 * water_noise(q * 3.7 + 9.0).x);
    float craters = 0.06 * water_noise(q * 8.0).x;
    float round = 0.80 + 0.20 * sqrt(max(1.0 - r * r, 0.0));
    return float4(float3(1.0, 0.98, 0.90) * (round - 0.20 * seas + craters), smoothstep(1.0 + fwidth(r), 1.0 - fwidth(r), r));
}

// By any time of day. Where the picture has clouds all around, "picture" is its color.
static float4 day_sky(SkyVaryings in, constant Sky &s, float3 picture) {
    SkyLook l = look_at_sky(in, s);
    float hidden = s.storm, clear = 1.0 - s.storm, dim = s.haze.a;
    float edge = smoothstep(s.low * (1.0 - hidden), mix(s.high, 0.16, hidden), l.p);
    float3 to_sun = beside(l, s.disc.xyz, s), to_moon = beside(l, s.moon.xyz, s);
    float sun = saturate(dot(to_sun, s.disc.xyz)), moon = saturate(dot(to_moon, s.moon.xyz)), warm = s.disc.w;
    float above = smoothstep(-0.004, 0.004, l.p);

    // Lights in the sky, behind the clouds
    float3 sun_color = mix(float3(1.0, 0.95, 0.82), float3(1.0, 0.78, 0.42), warm);
    float3 shining = sun_color * (smoothstep(0.9990 - 0.0006 * warm, 0.9996 - 0.0006 * warm, sun) + (0.55 + 0.2 * warm) * pow(sun, 420.0) + (0.16 + 0.22 * warm) * pow(sun, 24.0));
    shining *= s.disc.y > -0.12 ? smoothstep(-0.12, 0.0, s.disc.y) : 0.0;
    // By day there is no need to look for the moon and the stars
    float4 m = s.night > 0.0 && moon > 0.99 ? moon_at(to_moon, s.moon.xyz) : float4(0.0);
    float3 moonlight = float3(0.55, 0.68, 1.0) * (0.28 * pow(moon, 260.0) + 0.13 * pow(moon, 22.0)) * s.night * smoothstep(-0.12, 0.10, s.moon.y);

    float height = saturate(l.p / 4.0 + 0.05);
    float3 c = mix(s.horizon.rgb, s.top.rgb, smoothstep(0.0, mix(1.0, 0.75, warm), height));
    // The sunset is on one side
    float side = dot(normalize(l.d.xz + 0.0001), normalize(s.disc.xz));
    c = mix(c, mix(c, s.top.rgb * 1.25 + 0.10, 0.65 * smoothstep(0.35, -0.9, side)), warm);
    if (s.night * clear > 0.0 && l.p > 0.05) {
        c += s.night * clear * stars(l.d, s.time) * smoothstep(0.05, 0.5, l.p) * float3(0.85, 0.92, 1.0) * (1.0 - m.a);
    }
    c += clear * (shining + moonlight);
    c = mix(c, m.rgb, m.a * s.night * clear);
    c = min(c, 1.0);
    if (s.picture > 0.0) {
        // There is no ground, only more sky. Its clouds are where the picture isn't blue.
        c = mix(c, s.under.rgb, 0.55 * smoothstep(0.0, -3.5, l.p));
        float white = smoothstep(0.16, 0.90, picture.r), lit = smoothstep(0.20, 1.0, picture.r);
        float3 color = mix(s.under.rgb, s.cloud.rgb, lit * lit * (0.72 + 0.28 * smoothstep(-0.6, 0.8, side) * warm + 0.28 * (1.0 - warm)));
        color += clear * (1.0 - 0.6 * lit) * (0.30 * pow(sun, 9.0) * sun_color * (1.0 - s.night) + 0.55 * pow(moon, 14.0) * float3(0.75, 0.85, 1.0) * s.night);
        c = mix(c, min(color, 1.0), white * mix(0.95, 0.80, s.night) * (1.0 - edge)); // The new ones are above
    }
    c = mix(c, s.haze.rgb * 0.75, 0.85 * s.storm);

    float n = 0.0, cover = 0.0;
    if ((s.cloud.a > 0.0 || s.storm > 0.0) && edge > 0.0) {
        n = puffs(l.q, l.footprint, s.time, 6);
        float3 from = normalize(float3(s.sun.x, 0.0, s.sun.z) + 0.0001);
        float toward_sun = puffs(l.q + from.xz * 0.11, l.footprint, s.time, 4);
        float limit = mix(0.60 - 0.22 * s.cloud.a, 0.12, s.storm);
        cover = smoothstep(limit, limit + mix(0.10, 0.30, s.storm), n);
        float lit = saturate(0.62 + (n - toward_sun) * 2.6), thick = smoothstep(limit + 0.08, limit + 0.34, n);
        float3 white = mix(s.under.rgb, s.cloud.rgb, lit) * (1.0 - 0.08 * thick);
        white += clear * (1.0 - thick) * (0.20 * pow(sun, 9.0) * sun_color * (1.0 - s.night) + 0.55 * pow(moon, 14.0) * float3(0.75, 0.85, 1.0) * s.night);
        float dark = 0.4;
        if (s.storm > 0.05) {
            float heavy = puffs(l.q * 0.55 + 31.0 - s.travel * 0.25, l.footprint * 0.55, s.time, 5);
            float torn = smoothstep(0.50, 0.70, puffs(l.q * 1.5 - s.travel * 0.9 + 70.0, l.footprint * 1.5, s.time, 4));
            dark = mix(0.62, 0.15, smoothstep(0.30, 0.68, heavy)) + 0.16 * (lit - 0.5);
            dark = mix(dark, dark * 0.55 + 0.03, 0.75 * torn);
        }
        float far = smoothstep(0.42, 0.10, l.up);
        float3 rain = mix(float3(0.90, 0.97, 1.10) * dark * mix(dim, dim * 0.85, s.night), s.haze.rgb * 0.72, 0.6 * far);
        float3 color = mix(white, rain, smoothstep(0.05, 0.75, s.storm));
        cover *= mix(1.0 - 0.45 * far, 1.0, s.storm) * (s.picture > 0.0 ? edge : 1.0);
        c = mix(c, color, cover * mix(1.0, 0.86, s.night * clear));
    }

    if (s.picture > 0.0) {
        return float4(saturate(c), 1.0);
    }
    // Below, the picture stays and only changes its color
    float3 below = s.add.rgb + clear * above * (shining + moonlight) * smoothstep(0.0, 0.05, l.p + 0.05);
    if (l.p < 0.0 && clear > 0.0) {
        // The light of the sun or the moon on the sea
        float2 q = normalize(l.d.xz + 0.0001) / (0.012 - l.p * s.tan_half_fov) * 9.0;
        float small = max(length(dfdx(q)), length(dfdy(q)));
        float waves = water_noise(q + s.time * 0.25).x + 0.7 * water_noise(q.yx * 2.3 - s.time * 0.4 + 7.0).x;
        float ripples = mix(0.35, smoothstep(0.10, 0.75, waves), saturate(1.4 - small));
        float2 flat = normalize(l.d.xz + 0.0001);
        float under_sun = pow(saturate(dot(flat, normalize(s.disc.xz))), 90.0) * warm, under_moon = pow(saturate(dot(flat, normalize(s.moon.xz))), 130.0) * s.night * smoothstep(-0.1, 0.1, s.moon.y);
        below += clear * (0.25 + 0.75 * ripples) * (0.75 * under_sun * float3(1.0, 0.62, 0.28) + 0.42 * under_moon * float3(0.62, 0.74, 1.0));
    }
    return float4(saturate(c) * edge + below * (1.0 - edge), 1.0 - (1.0 - edge) * s.add.a);
}

// Above the sea
fragment float4 day_sky_fragment(SkyVaryings in [[stage_in]], constant Sky &s [[buffer(0)]]) {
    return day_sky(in, s, 0.0);
}

static float4 usual_sky(SkyVaryings in, constant Sky &s) {
    SkyLook l = look_at_sky(in, s);
    // The rain hides what is far away
    float hidden = s.storm * (1.0 - 0.8 * s.snow);
    float edge = smoothstep(s.low * (1.0 - hidden), mix(s.high, 0.16, hidden), l.p), toward = saturate(dot(l.d, s.sun.xyz));
    if (edge <= 0.0) {
        return float4(0.0);
    }
    float3 c = mix(s.horizon.rgb, s.top.rgb, smoothstep(0.0, 1.0, saturate(l.p / 4.0 + 0.05)));
    float clear = 1.0 - s.storm;
    c += clear * float3(1.0, 0.95, 0.82) * (smoothstep(0.9990, 0.9996, toward) + 0.55 * pow(toward, 420.0) + 0.16 * pow(toward, 24.0));
    c = min(c, 1.0);
    c = mix(c, s.haze.rgb * 0.75, 0.85 * s.storm);
    float alpha = max(s.horizon.a, s.storm);

    // Separate clouds, until they close
    float n = puffs(l.q, l.footprint, s.time, 6), toward_sun = puffs(l.q + s.sun.xz * 0.16, l.footprint, s.time, 4);
    float limit = mix(0.60 - 0.22 * s.cloud.a, 0.12, s.storm);
    float cover = smoothstep(limit, limit + mix(0.10, 0.30, s.storm), n);
    float lit = saturate(0.62 + (n - toward_sun) * 2.6), thick = smoothstep(limit + 0.08, limit + 0.34, n);
    float3 white = mix(s.cloud.rgb * float3(0.66, 0.74, 0.88), s.cloud.rgb, lit) * (1.0 - 0.08 * thick);
    white += clear * 0.20 * pow(toward, 9.0) * (1.0 - thick);
    // Rain clouds: heavy and dark, with torn lower ones that pass faster
    float dark = 0.4;
    if (s.storm > 0.05) {
        float heavy = puffs(l.q * 0.55 + 31.0 - s.travel * 0.25, l.footprint * 0.55, s.time, 5);
        float torn = smoothstep(0.50, 0.70, puffs(l.q * 1.5 - s.travel * 0.9 + 70.0, l.footprint * 1.5, s.time, 4));
        dark = mix(0.62, 0.15, smoothstep(0.30, 0.68, heavy)) + 0.16 * (lit - 0.5);
        dark = mix(dark, dark * 0.55 + 0.03, 0.75 * torn);
    }
    float3 rain = mix(float3(0.90, 0.97, 1.10) * dark, float3(0.70, 0.73, 0.82) + 0.45 * (dark - 0.35), s.snow);
    float far = smoothstep(0.42, 0.10, l.up);
    rain = mix(rain, s.haze.rgb * mix(0.72, 0.95, s.snow), 0.6 * far);
    float3 color = mix(white, rain, smoothstep(0.05, 0.75, s.storm));
    cover *= mix(1.0 - 0.45 * far, 1.0, s.storm);
    c = mix(c, color, cover);
    alpha = max(alpha, cover * max(step(0.001, s.cloud.a), s.storm)) * edge;
    return float4(saturate(c) * alpha, alpha);
}

fragment float4 sky_fragment(SkyVaryings in [[stage_in]], constant Sky &s [[buffer(0)]]) {
    return usual_sky(in, s);
}

// Among clouds: by day it is the picture, and then the same clouds in other colors
fragment float4 cloud_sky_fragment(SkyVaryings in [[stage_in]], float4 picture [[color(0)]], constant Sky &s [[buffer(0)]], constant Sky &usual [[buffer(1)]]) {
    float4 changed = day_sky(in, s, picture.rgb);
    if (s.picture < 1.0) {
        float4 over = usual_sky(in, usual);
        changed.rgb = mix(over.rgb + picture.rgb * (1.0 - over.a), changed.rgb, s.picture);
    }
    return changed;
}

// At night only the light of the picture changes, so the black trees in it stay in front
fragment float4 night_sky_fragment(SkyVaryings in [[stage_in]], constant Sky &s [[buffer(0)]]) {
    SkyLook l = look_at_sky(in, s);
    float n = puffs(l.q, l.footprint, s.time, 6), heavy = puffs(l.q * 0.55 + 31.0, l.footprint * 0.55, s.time, 4);
    float cover = smoothstep(mix(0.46, 0.22, s.storm), mix(0.66, 0.50, s.storm), n);
    float light = mix(1.0, mix(0.95, 0.22, smoothstep(0.32, 0.66, heavy)), cover * (0.55 + 0.45 * s.storm));
    light += 0.35 * cover * (1.0 - cover) * 2.0;
    return float4(float3(max(light - 1.0, 0.0)), min(light, 1.0));
}
)MSL";

static struct {
    MTLRenderPipelineDescriptor *descs[4]; // [kind]: usual, night with black trees, any time of day above the sea and among clouds
    id<MTLRenderPipelineState> pipelines[4][3]; // [kind][sample shift]
} sky;

static void init_sky(void) {
    NSError *error = nil;
    id<MTLLibrary> library = [mtl.device newLibraryWithSource:[NSString stringWithFormat:@"#include <metal_stdlib>\nusing namespace metal;\n%@%@", waves_source, sky_source] options:nil error:&error];
    if (library == nil) {
        fatal("shader compilation failed", error);
    }
    for (int kind = 0; kind < 4; kind++) {
        const bool night = kind == 1;
        MTLRenderPipelineDescriptor *desc = sky.descs[kind] = [MTLRenderPipelineDescriptor new];
        desc.label = night ? @"night sky" : @"sky";
        desc.vertexFunction = [library newFunctionWithName:@"sky_vertex"];
        desc.fragmentFunction = [library newFunctionWithName:night ? @"night_sky_fragment" : kind == 2 ? @"day_sky_fragment" : kind == 3 ? @"cloud_sky_fragment" : @"sky_fragment"];
        desc.depthAttachmentPixelFormat = DEPTH_FORMAT;
        MTLRenderPipelineColorAttachmentDescriptor *color = desc.colorAttachments[0];
        color.pixelFormat = COLOR_FORMAT;
        color.writeMask = MTLColorWriteMaskRed | MTLColorWriteMaskGreen | MTLColorWriteMaskBlue; // The alpha of the scene has another meaning
        color.blendingEnabled = YES;
        color.sourceRGBBlendFactor = night ? MTLBlendFactorDestinationColor : MTLBlendFactorOne;
        color.destinationRGBBlendFactor = night ? MTLBlendFactorSourceAlpha : MTLBlendFactorOneMinusSourceAlpha;
    }
    gCanDrawClouds = gCanDrawPuddles = true;
}

// Right after the picture, before the rest of the scene
static void gfx_metal_draw_sky(int background) {
    // Colors of the originals. The opacity of the new sky is 0 where the picture itself moves.
    static const struct { bool used; float top[3], horizon[4], cloud[4], low, high; } looks[] = {
        [0] = { true, { 0.25f, 0.27f, 1.00f }, { 0.34f, 0.70f, 1.00f, 1.0f }, { 1.00f, 1.00f, 1.00f, 0.50f }, 0.10f, 0.42f }, // Sea
        [3] = { true, { 0.02f, 0.03f, 0.42f }, { 0.12f, 0.25f, 0.98f, 1.0f }, { 1.00f, 1.00f, 1.00f, 0.16f }, 0.30f, 0.75f }, // Below clouds
        [4] = { true, { 0.55f, 0.56f, 0.90f }, { 0.80f, 0.77f, 0.91f, 1.0f }, { 0.95f, 0.94f, 0.99f, 0.70f }, 0.28f, 0.65f }, // Snow mountains
        [5] = { true, { 0.25f, 0.25f, 0.94f }, { 0.42f, 0.78f, 0.80f, 1.0f }, { 0.98f, 0.99f, 0.93f, 0.46f }, 0.40f, 0.80f }, // Desert
        [6] = { true, { 0 }, { 0 }, { 0 }, 0.0f, 0.0f }, // Haunted, at night
        [8] = { true, { 0.20f, 0.45f, 0.85f }, { 0.20f, 0.45f, 0.85f, 0.0f }, { 1.00f, 1.00f, 1.00f, 0.0f }, 0.02f, 0.30f }, // Above clouds
    };
    const struct SceneEffects *scene = &gSceneEffects;
    if (mtl.encoder == nil || !mtl.in_scene || !scene->valid || scene->underwater || background < 0
        || background >= (int) (sizeof(looks) / sizeof(looks[0])) || !looks[background].used) {
        return;
    }
    @autoreleasepool {
        id<MTLRenderCommandEncoder> enc = mtl.encoder;
        const struct SceneDay *day = &scene->day;
        int night = background == 6 ? 1 : !day->active ? 0 : background == 0 ? 2 : background == 3 && (day->own_haze > 0.0f || (configClouds && scene->clouds > 0.0f)) ? 3 : 0, shift = mtl.pass_sample_shift;
        const float back = scene->particles.halfway ? 0.5f : 0.0f; // This is the frame between two updates
        struct SkyUniforms u;

        memset(&u, 0, sizeof(u));
        if (sky.pipelines[night][shift] == nil) {
            NSError *error = nil;
            sky.descs[night].rasterSampleCount = 1 << shift;
            sky.pipelines[night][shift] = [mtl.device newRenderPipelineStateWithDescriptor:sky.descs[night] error:&error];
            if (sky.pipelines[night][shift] == nil) {
                fatal("pipeline creation failed", error);
            }
        }
        u.tan_half_fov = scene->tan_half_fov;
        u.aspect = (float) mtl.scene_color.width / mtl.scene_color.height;
        for (int a = 0; a < 3; a++) {
            for (int b = 0; b < 3; b++) {
                u.axes[a][b] = b == 2 ? -scene->axes[a][b] : scene->axes[a][b];
            }
            u.top[a] = looks[background].top[a];
            u.haze[a] = scene->haze_color[a];
        }
        // How far the middle of the screen is above the horizon of the picture, as in calculate_skybox_scaled_y
        float pitch = asinf(fminf(fmaxf(u.axes[1][2], -1.0f), 1.0f)) * 57.29578f;
        u.center = (fminf(fmaxf(4.0f * pitch + 600.0f, 240.0f), 960.0f) - 600.0f) / 120.0f;
        u.sun[0] = 0.48f, u.sun[1] = 0.74f, u.sun[2] = 0.47f; // Like that of the shadows
        memcpy(u.horizon, looks[background].horizon, sizeof(u.horizon));
        memcpy(u.cloud, looks[background].cloud, sizeof(u.cloud));
        u.low = looks[background].low;
        u.high = looks[background].high;
        u.storm = configClouds ? scene->clouds : 0.0f;
        u.snow = scene->snow > 0.0f;
        u.time = scene->particles.time;
        for (int a = 0; a < 2; a++) {
            u.travel[a] = scene->cloud_travel[a] - scene->cloud_step[a] * back;
        }

        memcpy(u.sun, day->light_from, sizeof(day->light_from));
        if (night == 3) {
            [enc setFragmentBytes:&u length:sizeof(u) atIndex:1];
        }
        if (night >= 2) {
            memcpy(u.top, day->top, sizeof(day->top));
            memcpy(u.horizon, day->horizon, sizeof(day->horizon));
            memcpy(u.cloud, day->cloud, sizeof(day->cloud));
            memcpy(u.under, day->under, sizeof(day->under));
            memcpy(u.add, day->add, sizeof(day->add));
            memcpy(u.disc, day->sun, sizeof(day->sun));
            memcpy(u.moon, day->moon, sizeof(day->moon));
            u.cloud[3] = configClouds ? u.cloud[3] * (1.0f - 0.35f * day->night) : 0.0f;
            u.add[3] = day->keep;
            u.disc[3] = day->own_haze * (1.0f - day->night);
            u.haze[3] = day->bright;
            // Rain clouds are dark below too
            u.picture = night == 3 ? day->own_haze + (1.0f - day->own_haze) * u.storm : 0.0f;
            u.night = day->night;
        }

        [enc setRenderPipelineState:sky.pipelines[night][shift]];
        [enc setDepthStencilState:mtl.depth_states[0][0]];
        [enc setDepthBias:0.0f slopeScale:0.0f clamp:0.0f];
        MTLViewport whole = { 0, 0, mtl.scene_color.width, mtl.scene_color.height, 0, 1 };
        [enc setViewport:whole];
        [enc setFragmentBytes:&u length:sizeof(u) atIndex:0];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        bool scissor_valid = applied.scissor_valid, scissor_empty = applied.scissor_empty;
        memset(&applied, 0, sizeof(applied));
        applied.scissor_valid = scissor_valid, applied.scissor_empty = scissor_empty;
    }
}
