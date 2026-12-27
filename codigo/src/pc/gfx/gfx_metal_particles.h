// Part of gfx_metal.m: rain, snow, sand, embers, leaves, bubbles and what is thrown up by the player.
// The GPU works out where each particle is, so that there can be thousands of them.

enum ParticleLayer {
    LAYER_RAIN, LAYER_RAIN_SPLASH, LAYER_RAIN_MIST, LAYER_SNOW, LAYER_DRIFT, LAYER_SAND, LAYER_DUST, LAYER_EMBERS, LAYER_WIND, LAYER_LEAVES,
    LAYER_POLLEN, LAYER_SPECKS, LAYER_BUBBLES, LAYER_BURSTS, LAYER_TREASURES, NUM_PARTICLE_LAYERS
};

// Must match struct Air in particle_source
struct ParticleUniforms {
    float near, far, tan_half_fov, aspect;
    float axes[3][4], camera[4];         // Size of a pixel at distance 1 in the last one
    float center[4];                     // Of the boxes, and the time
    float wind[4];                       // Per second, and how strong it is from 0 to 1
    float travel[PARTICLE_GROUPS][4];
    float velocity[PARTICLE_GROUPS][4];  // Per second
    float pollen_travel[4];
    float light[4], tint[4];             // Tint: of the sand, or of the water
    int32_t first_cell[2];
    float amount, water_level;
};
struct ParticleLayerUniforms {
    int32_t layer;
    float size, height; // Of the box
    float amount;
};

static NSString *const particle_source = @R"MSL(
constant int GROUPS = 8;
constant int CELLS = 64;
constant float CELL_SIZE = 56.0;
constant int BURST_SIZE = 72;

enum Layer { RAIN, RAIN_SPLASH, RAIN_MIST, SNOW, DRIFT, SAND, DUST, EMBERS, WIND, LEAVES, POLLEN, SPECKS, BUBBLES, BURSTS, TREASURES };

struct Air {
    float near, far, tan_half_fov, aspect;
    float4 axes[3]; // Of the world, with z away from the camera
    float4 camera;
    float4 center;
    float4 wind;
    float4 travel[GROUPS];
    float4 velocity[GROUPS];
    float4 pollen_travel;
    float4 light, tint;
    int2 first_cell;
    float amount, water_level;
};
struct LayerInfo {
    int layer;
    float size, height;
    float amount;
};
struct Cell {
    float height;
    packed_float2 slope;
    float water;
};
struct Burst {
    packed_float3 position;
    float start, strength;
    int kind;
};
struct Treasure {
    packed_float3 position, last;
    float radius;
    int kind;
};
struct Leaf {
    packed_float3 position;
    float size;
    packed_float3 normal;
    float lies;
    packed_float3 turn;
    int color;
};
constant int PER_TREASURE = 9;
struct ParticleVaryings {
    float4 position [[position]];
    float4 color; // Not multiplied by the alpha
    float2 uv;
    float2 extra;
    int shape [[flat]];
};
enum Shape { SHAPE_STREAK, SHAPE_DOT, SHAPE_FLAKE, SHAPE_CLOUD, SHAPE_WISP, SHAPE_LEAF, SHAPE_RING, SHAPE_BUBBLE, SHAPE_GLOW, SHAPE_HALO, SHAPE_TWINKLE };

static float4 random4(uint n) {
    uint4 v = uint4(n, n ^ 0x9E3779B9u, n * 31u + 7u, n * 131u + 101u) * 1664525u + 1013904223u;
    v.x += v.y * v.w; v.y += v.z * v.x; v.z += v.x * v.y; v.w += v.y * v.z;
    v ^= v >> 16;
    v.x += v.y * v.w; v.y += v.z * v.x; v.z += v.x * v.y; v.w += v.y * v.z;
    return float4(v >> 8) / 16777216.0;
}

static bool cell_at(float2 p, constant Air &g, const device Cell *cells, thread Cell &cell) {
    int2 c = int2(floor(p / CELL_SIZE));
    if (any(c < g.first_cell) || any(c >= g.first_cell + CELLS)) {
        return false;
    }
    c &= CELLS - 1;
    cell = cells[c.y * CELLS + c.x];
    return true;
}
// Of the ground, or very low where it isn't known
static float ground_at(float2 p, constant Air &g, const device Cell *cells) {
    Cell cell;
    if (!cell_at(p, g, cells, cell)) {
        return -20000.0;
    }
    float2 off = p - (floor(p / CELL_SIZE) + 0.5) * CELL_SIZE;
    return cell.height + dot(clamp(float2(cell.slope), -1.5, 1.5), off);
}

// The box is always around the camera, and what leaves it on one side comes in on the other
static float3 in_box(float3 random, float3 travel, float3 size, constant Air &g) {
    float3 corner = g.center.xyz - 0.5 * size;
    return corner + fract(random + (travel - corner) / size) * size;
}

static float4 project(float3 p, constant Air &g) {
    float3 rel = p - g.camera.xyz;
    float3 v = g.axes[0].xyz * rel.x + g.axes[1].xyz * rel.y + g.axes[2].xyz * rel.z;
    return float4(v.x / (g.tan_half_fov * g.aspect), v.y / g.tan_half_fov, g.far * (v.z - g.near) / (g.far - g.near), v.z);
}

vertex ParticleVaryings particle_vertex(uint k [[vertex_id]], uint n [[instance_id]], constant Air &g [[buffer(0)]], constant LayerInfo &l [[buffer(1)]],
                                        const device Cell *cells [[buffer(2)]], const device Burst *bursts [[buffer(3)]],
                                        const device Treasure *treasures [[buffer(4)]], const device Leaf *leaves [[buffer(5)]]) {
    float2 corner = float2(k & 1 ? 1.0 : -1.0, k & 2 ? 1.0 : -1.0);
    ParticleVaryings out;
    out.position = float4(0.0, 0.0, -1.0, 1.0); // Not drawn
    out.color = 0.0;
    out.uv = corner;
    out.extra = 0.0;
    out.shape = SHAPE_DOT;

    float4 r = random4(n * 2u + uint(l.layer) * 65537u), q = random4(n * 2u + 1u + uint(l.layer) * 65537u);
    int group = int(n % uint(GROUPS));
    float3 size = float3(l.size, l.height, l.size), p = 0.0, travel = g.travel[group].xyz, velocity = g.velocity[group].xyz;
    float time = g.center.w, pixel = g.camera.w;
    float3 right = float3(g.axes[0].x, g.axes[1].x, g.axes[2].x), up = float3(g.axes[0].y, g.axes[1].y, g.axes[2].y);
    float3 a = 0.0, b = 0.0; // Half of the quad
    float3 light = g.light.rgb;
    float width = 0.0; // Set for what turns to the camera
    float alpha = 1.0, floor_y = -20000.0;
    bool lands = false;
    float3 color = 1.0;
    float3 streak = 0.0;

    switch (l.layer) {
        case RAIN:
            p = in_box(r.xyz, travel, size, g);
            streak = velocity * (0.024 + 0.012 * r.w);
            width = 0.55 + 0.35 * q.x;
            color = float3(0.80, 0.86, 0.94) * light;
            alpha = 0.42 + 0.22 * q.y;
            out.shape = SHAPE_STREAK;
            lands = true;
            break;
        case RAIN_SPLASH: {
            // Drops that jump up where the rain lands, and a ring
            uint splash = n / 4u, part = n % 4u;
            float4 s = random4(splash * 3u + 11u);
            float t = time * (3.0 + s.w) + s.z * 7.0, turn = floor(t), age = t - turn;
            float4 where = random4(splash * 3u + 12u + uint(turn) * 7919u);
            float3 at = in_box(float3(where.x, 0.5, where.y), 0.0, size, g);
            Cell cell;
            if (!cell_at(at.xz, g, cells, cell) || cell.height < -15000.0 || (part == 0u && cell.water > 0.0)) {
                return out;
            }
            at.y = ground_at(at.xz, g, cells) + 1.5;
            if (part == 0u) {
                float2 slope = clamp(float2(cell.slope), -1.5, 1.5);
                float radius = 2.0 + 13.0 * age;
                a = float3(1.0, slope.x, 0.0) * radius;
                b = float3(0.0, slope.y, 1.0) * radius;
                out.shape = SHAPE_RING;
                alpha = 0.34 * (1.0 - age);
                p = at;
            } else {
                float angle = (where.z + float(part) / 3.0) * 6.2832, out_speed = 16.0 + 26.0 * q.x, up_speed = 20.0 + 26.0 * q.y;
                p = at + float3(cos(angle) * out_speed * age, up_speed * age * (1.0 - age) * 1.6, sin(angle) * out_speed * age) * 0.55;
                width = 0.7 + 0.6 * q.z;
                alpha = 0.7 * (1.0 - age * age);
            }
            color = float3(0.86, 0.91, 0.97) * light;
            break;
        }
        case RAIN_MIST:
            // Curtains of finer drops
            p = in_box(r.xyz, travel * float3(1.0, 0.25, 1.0), size, g);
            width = 260.0 + 220.0 * r.w;
            color = float3(0.74, 0.80, 0.87) * light;
            alpha = 0.085;
            out.shape = SHAPE_CLOUD;
            break;
        case SNOW: {
            p = in_box(r.xyz, travel, size, g);
            float flutter = 0.6 + 1.1 * q.x, swing = 6.0 + 13.0 * q.y;
            p += float3(sin(time * flutter + r.w * 6.28), 0.35 * sin(time * flutter * 1.7 + q.z * 6.28), cos(time * flutter * 0.83 + q.w * 6.28)) * swing;
            width = l.size > 3000.0 ? 4.0 + 4.0 * r.w : 1.7 + 3.4 * r.w * r.w * r.w + 1.1 * q.z;
            float angle = q.w * 6.28 + time * (q.x - 0.5) * 2.0;
            float3 x = right * cos(angle) + up * sin(angle), y = up * cos(angle) - right * sin(angle);
            right = x, up = y;
            color = mix(float3(0.90, 0.94, 1.0), float3(1.0), q.z) * light;
            alpha = 0.92;
            out.shape = SHAPE_FLAKE;
            out.extra.x = r.w;
            lands = true;
            break;
        }
        case DRIFT: {
            // Snow or sand that the wind blows over the ground
            p = in_box(float3(r.x, 0.5, r.z), g.travel[GROUPS - 1].xyz * float3(1.0, 0.0, 1.0), size, g);
            float2 f = p.xz / CELL_SIZE - 0.5, i = floor(f);
            f -= i;
            float h[4], low = 1e9, high = -1e9;
            for (int j = 0; j < 4; j++) {
                Cell cell;
                if (!cell_at((i + float2(j & 1, j >> 1) + 0.5) * CELL_SIZE, g, cells, cell) || cell.water > 0.0) {
                    return out;
                }
                h[j] = cell.height;
                low = min(low, h[j]), high = max(high, h[j]);
            }
            float3 along = float3(g.wind.x, 0.0, g.wind.z);
            float speed = length(along);
            if (speed < 1.0) {
                return out;
            }
            along /= speed;
            float2 rise = float2(mix(h[1] - h[0], h[3] - h[2], f.y), mix(h[2] - h[0], h[3] - h[1], f.x)) / CELL_SIZE;
            along.y = dot(rise, along.xz);
            p.y = mix(mix(h[0], h[1], f.x), mix(h[2], h[3], f.x), f.y) + 5.0 + 24.0 * r.w * r.w;
            a = along * (70.0 + 110.0 * q.x);
            b = float3(0.0, 1.0, 0.0) * (7.0 + 13.0 * q.y);
            float phase = fract(time * (0.25 + 0.2 * q.z) + q.w);
            alpha = l.amount * 0.72 * sin(phase * 3.1416) * saturate(2.2 - (high - low) / 34.0);
            color = mix(g.tint.rgb, float3(1.0), 0.45) * light;
            out.shape = SHAPE_WISP;
            out.extra = float2(q.w * 37.0, phase);
            break;
        }
        case SAND:
            p = in_box(r.xyz, travel, size, g);
            p.y += 7.0 * sin(time * (2.0 + 3.0 * q.x) + r.w * 6.28);
            streak = velocity * 0.020;
            width = 0.6 + 0.8 * q.x * q.x;
            color = (q.y < 0.35 ? g.tint.rgb * 0.62 : mix(g.tint.rgb, float3(1.0, 0.94, 0.80), 0.6)) * light;
            alpha = 0.80;
            out.shape = SHAPE_STREAK;
            lands = true;
            break;
        case DUST:
            p = in_box(r.xyz, travel, size, g);
            width = 190.0 + 260.0 * r.w;
            color = g.tint.rgb * light;
            alpha = 0.24 * l.amount;
            out.shape = SHAPE_CLOUD;
            break;
        case EMBERS: {
            p = in_box(r.xyz, travel, size, g);
            p += float3(sin(time * 1.3 + r.w * 6.28), 0.0, cos(time * 1.1 + q.x * 6.28)) * (10.0 + 18.0 * q.y);
            float life = fract(time * (0.13 + 0.12 * q.z) + q.w), fade = saturate(life * 8.0) * (1.0 - life);
            if (n % 3u == 0u) {
                width = 1.4 + 2.6 * r.w;
                color = float3(0.20, 0.18, 0.17);
                alpha = 0.75 * fade;
                out.shape = SHAPE_FLAKE;
                out.extra.x = r.w;
            } else {
                float flicker = 0.7 + 0.3 * sin(time * (9.0 + 8.0 * q.x) + r.w * 6.28);
                width = (4.6 + 5.5 * r.w * r.w) * (0.6 + 0.4 * fade);
                color = mix(float3(1.0, 0.24, 0.03), float3(1.0, 0.66, 0.22), fade) * flicker;
                alpha = saturate(fade * 2.0);
                out.shape = SHAPE_GLOW;
            }
            break;
        }
        case WIND: {
            // Long thin threads of air
            p = in_box(r.xyz, travel, size, g);
            float life = fract(time * (0.5 + 0.4 * q.x) + q.y);
            streak = velocity * (0.22 + 0.16 * q.z);
            width = 1.0 + 0.9 * r.w;
            alpha = 0.50 * sin(life * 3.1416);
            out.shape = SHAPE_STREAK;
            break;
        }
        case LEAVES: {
            Leaf leaf = leaves[n];
            p = float3(leaf.position);
            float s = leaf.size * (1.0 + 0.30 * leaf.lies), u = leaf.turn[0], v = leaf.turn[1];
            if (s <= 0.0) {
                return out;
            }
            float3 normal = normalize(float3(sin(u) * cos(v), cos(u) * 0.8 + 0.25, sin(v)));
            normal = normalize(mix(normal * (normal.y < 0.0 ? mix(1.0, -1.0, step(0.5, leaf.lies)) : 1.0), float3(leaf.normal), leaf.lies));
            float3 x = normalize(cross(normal, float3(sin(leaf.turn[2]), 0.3 * (1.0 - leaf.lies), cos(leaf.turn[2]))));
            s *= smoothstep(30.0, 210.0, dot(p - g.camera.xyz, float3(g.axes[0].z, g.axes[1].z, g.axes[2].z))); // Never large and blurred in front of everything
            a = x * s;
            b = cross(normal, x) * s * 0.52;
            const float3 colors[7] = { float3(0.34, 0.50, 0.14), float3(0.27, 0.42, 0.13), float3(0.52, 0.55, 0.18), float3(0.66, 0.42, 0.13),
                                       float3(0.78, 0.58, 0.18), float3(0.64, 0.29, 0.10), float3(0.50, 0.31, 0.14) };
            float shine = abs(dot(normal, normalize(float3(0.48, 0.74, 0.47))));
            color = colors[leaf.color] * (0.62 + 0.7 * shine) * light;
            out.shape = SHAPE_LEAF;
            break;
        }
        case POLLEN: {
            p = in_box(r.xyz, g.pollen_travel.xyz, size, g);
            p += float3(sin(time * 0.31 + r.w * 6.28), sin(time * 0.23 + q.x * 6.28), cos(time * 0.27 + q.y * 6.28)) * 32.0;
            width = 0.9 + 1.1 * q.z * q.z;
            alpha = 0.55 * l.amount * (0.6 + 0.4 * sin(time * (0.8 + q.w) + r.w * 20.0));
            color = float3(1.0, 0.97, 0.84) * light;
            lands = true;
            break;
        }
        case SPECKS: {
            p = in_box(r.xyz, g.travel[n % 6u].xyz, size, g);
            p += float3(sin(time * 0.24 + r.w * 6.28), sin(time * 0.19 + q.x * 6.28), cos(time * 0.21 + q.y * 6.28)) * 26.0;
            width = 1.0 + 2.4 * q.z * q.z * q.z;
            color = mix(g.tint.rgb, float3(0.86, 0.96, 1.0), 0.62);
            alpha = 0.80 * (0.5 + 0.5 * q.w);
            if (p.y > g.water_level - 4.0) {
                return out;
            }
            break;
        }
        case BUBBLES: {
            // In columns, as they come out of the ground in some places
            float4 column = random4((n / 9u) * 5u + 3u);
            p = in_box(float3(column.x, r.y, column.z), g.travel[GROUPS - 2 + int(n / 9u % 2u)].xyz * float3(0.0, 1.0, 0.0), size, g);
            p.xz += (r.xz - 0.5) * 60.0 + float2(sin(time * 2.6 + r.w * 6.28), cos(time * 2.2 + q.x * 6.28)) * (3.0 + 5.0 * q.y);
            width = 1.4 + 4.6 * q.z * q.z;
            color = mix(g.tint.rgb, float3(0.90, 0.98, 1.0), 0.75);
            alpha = 0.8;
            out.shape = SHAPE_BUBBLE;
            if (p.y > g.water_level - 6.0) {
                return out;
            }
            break;
        }
        case BURSTS: {
            Burst burst = bursts[n / uint(BURST_SIZE)];
            float age = time - burst.start, strength = burst.strength;
            int part = int(n % uint(BURST_SIZE));
            r = random4(n * 2u + uint(fract(burst.start) * 65536.0) * 577u);
            q = random4(n * 2u + 1u + uint(fract(burst.start) * 65536.0) * 577u);
            if (strength <= 0.0 || age < 0.0 || float(part) > float(BURST_SIZE) * min(0.25 + 0.75 * strength, 1.0)) {
                return out;
            }
            if (burst.kind == 4) {
                float life = 1.3 + 1.0 * r.y, t = age / life;
                if (t >= 1.0 || part % 5 != 0) {
                    return out;
                }
                p = float3(burst.position) + float3((r.x - 0.5) * 520.0 * strength, (20.0 + 150.0 * r.w) * (1.0 - exp(-1.6 * age)), (r.z - 0.5) * 520.0 * strength);
                p += g.wind.xyz * age * 0.3;
                width = (60.0 + 70.0 * q.x) * (0.6 + 0.8 * t);
                alpha = 0.20 * sin(t * 3.1416);
                color = float3(0.92, 0.96, 1.0) * light;
                out.shape = SHAPE_CLOUD;
                break;
            }
            if (burst.kind == 6) {
                // Torn blades of grass that turn while they fall, and a few crumbs of earth
                float life = 0.9 + 0.7 * r.y, t = age / life, angle = r.x * 6.2832;
                if (t >= 1.0 || part % 4 == 3) {
                    return out;
                }
                float drag = (1.0 - exp(-2.6 * age)) / 2.6;
                p = float3(burst.position) + float3(cos(angle), 0.0, sin(angle)) * (26.0 + (60.0 + 190.0 * r.z) * drag);
                p.y += (260.0 + 330.0 * r.w) * drag * min(strength, 1.3) - 190.0 * age * age + 4.0;
                p += g.wind.xyz * age * 0.3;
                if (p.y < burst.position[1] + 1.0) {
                    return out;
                }
                alpha = 1.0 - t * t * t;
                if (part % 9 == 0) {
                    width = 1.2 + 1.4 * q.x;
                    color = float3(0.36, 0.25, 0.14) * light;
                    break;
                }
                float u = age * (5.0 + 7.0 * q.x) + r.w * 40.0, v = age * (4.0 + 5.0 * q.y) + q.w * 6.28, s = 6.0 + 5.0 * q.z;
                s *= smoothstep(30.0, 210.0, dot(p - g.camera.xyz, float3(g.axes[0].z, g.axes[1].z, g.axes[2].z)));
                float3 normal = normalize(float3(sin(u) * cos(v), cos(u) * 0.8 + 0.25, sin(v)));
                float3 x = normalize(cross(normal, float3(sin(u * 0.4), 0.3, cos(u * 0.4))));
                a = x * s;
                b = cross(normal, x) * s * 0.24;
                color = mix(float3(0.13, 0.42, 0.06), float3(0.32, 0.66, 0.13), q.y) * (0.75 + 0.45 * abs(normal.y)) * light;
                out.shape = SHAPE_LEAF;
                break;
            }
            bool mud = burst.kind == 5, liquid = burst.kind == 0 || mud;
            float angle = r.x * 6.2832, life = (liquid ? 0.55 : 0.75) + 0.55 * r.y, t = age / life;
            if (t >= 1.0) {
                return out;
            }
            float3 direction = float3(cos(angle), 0.0, sin(angle)), start = float3(burst.position);
            if (liquid && part % 9 != 0) {
                // Drops of water
                float3 v = direction * (50.0 + 190.0 * r.z) * sqrt(strength) + float3(0.0, (190.0 + 420.0 * r.w) * sqrt(strength), 0.0);
                p = start + direction * 22.0 * strength * q.x + v * age - float3(0.0, 780.0 * age * age, 0.0);
                if (p.y < start.y - 2.0) {
                    return out;
                }
                streak = (v - float3(0.0, 1560.0 * age, 0.0)) * 0.018;
                width = (1.0 + 1.9 * q.y * q.y) * (1.0 + (mud ? 1.6 : 0.8) * max(strength - 0.75, 0.0)); // Large drops when he falls into it
                color = (mud ? mix(float3(0.24, 0.15, 0.08), float3(0.36, 0.24, 0.14), q.z) : mix(float3(0.80, 0.91, 1.0), float3(1.0), q.z)) * light;
                alpha = 0.85 * (1.0 - t * t);
                out.shape = SHAPE_STREAK;
            } else {
                // Spray, powder or dust
                float spread = liquid ? 95.0 : 62.0;
                p = start + direction * (12.0 + spread * (0.4 + 0.6 * r.z) * (1.0 - exp(-3.0 * age))) * sqrt(strength);
                p.y += (liquid ? 60.0 : 34.0) * r.w * strength * (1.0 - exp(-3.5 * age)) + 3.0;
                p += g.wind.xyz * age * 0.25;
                bool grain = !liquid && part % 3 != 0;
                width = grain ? 0.8 + 1.3 * q.x : (liquid ? 16.0 : 9.0) * (0.6 + 0.6 * q.x) * (0.5 + 1.4 * t) * sqrt(strength);
                if (grain) {
                    p.y += 46.0 * r.w * age * strength * 2.0 - 190.0 * age * age;
                    if (p.y < start.y) {
                        return out;
                    }
                }
                color = (burst.kind == 2 ? float3(0.86, 0.72, 0.50) : mud ? float3(0.34, 0.24, 0.15) : burst.kind == 3 ? float3(0.52, 0.42, 0.31) : float3(0.95, 0.98, 1.0)) * light;
                alpha = (1.0 - t) * (grain ? 0.8 : liquid ? 0.20 : 0.26);
                out.shape = grain ? SHAPE_DOT : SHAPE_CLOUD;
            }
            break;
        }
        case TREASURES: {
            // A faint light around stars and coins, and small sparks on them
            Treasure treasure = treasures[n / uint(PER_TREASURE)];
            int part = int(n % uint(PER_TREASURE));
            bool star = treasure.kind == 0;
            const float3 colors[4] = { float3(1.0, 0.80, 0.16), float3(1.0, 0.76, 0.18), float3(0.28, 0.56, 1.0), float3(1.0, 0.24, 0.16) };
            float3 middle = float3(treasure.position), to_camera = g.camera.xyz - middle;
            float away = length(to_camera), reach = star ? 7000.0 : 3600.0;
            to_camera /= max(away, 1.0);
            alpha = smoothstep(reach, 0.6 * reach, away);
            r = random4(n * 7u + 11u);
            if (alpha <= 0.0 || (part > 3 && !star)) {
                return out;
            }
            if (part == 0) {
                p = middle - to_camera * treasure.radius * 0.9;
                width = treasure.radius * (star ? 3.0 : 2.4) * (1.0 + 0.06 * sin(time * 2.0 + r.x * 6.28));
                alpha *= (star ? 0.72 : 0.44) * (0.88 + 0.12 * sin(time * 2.0 + r.x * 6.28));
                color = colors[treasure.kind];
                out.shape = SHAPE_HALO;
                break;
            }
            float turns = time / (1.0 + 0.8 * r.x) + r.y * 7.0, t = fract(turns);
            r = random4(n * 7u + uint(floor(turns)) * 7919u);
            if (r.w > (star ? 0.85 : 0.62)) {
                return out;
            }
            float3 way = normalize(r.xyz - 0.5 + 0.001);
            way *= dot(way, to_camera) < 0.0 ? -1.0 : 1.0;
            p = middle + way * treasure.radius * (star ? 1.05 : 0.95) + to_camera * treasure.radius * 0.35;
            p.y += 10.0 * t;
            float shown = sin(t * 3.1416);
            width = treasure.radius * (star ? 0.31 : 0.35) * (0.6 + 0.6 * r.y) * shown;
            alpha *= shown;
            color = mix(colors[treasure.kind], float3(1.0), 0.6);
            out.shape = SHAPE_TWINKLE;
            break;
        }
    }

    if (lands) {
        floor_y = ground_at(p.xz, g, cells);
        if (p.y < floor_y) {
            return out;
        }
    }

    // Nothing pops up at the sides of the box, or right in front of the camera
    float3 rel = p - g.camera.xyz;
    float distance = length(rel), depth = dot(rel, float3(g.axes[0].z, g.axes[1].z, g.axes[2].z));
    if (depth < 12.0) {
        return out;
    }
    bool large = out.shape == SHAPE_CLOUD;
    if (l.layer != BURSTS && l.layer != TREASURES && l.layer != LEAVES) {
        float3 side = abs(p - g.center.xyz) / (0.5 * size);
        alpha *= smoothstep(1.0, 0.80, max(side.x, side.z));
    }
    alpha *= large ? smoothstep(60.0, 420.0, depth) : smoothstep(14.0, 110.0, depth);

    if (width > 0.0) {
        // Thinner than a pixel means fainter instead
        float least = 0.62 * pixel * depth;
        if (width < least) {
            alpha *= pow(width / least, 1.3);
            width = least;
        }
        // What is very near is out of focus
        if (!large) {
            float blur = saturate(1.0 - depth / 260.0);
            alpha *= 1.0 - 0.6 * blur;
            width *= 1.0 + 0.6 * blur;
        }
        if (out.shape == SHAPE_STREAK) {
            float3 across = cross(streak, rel);
            float len = length(across);
            if (len < 0.001) {
                return out;
            }
            a = streak * 0.5 + normalize(streak) * width;
            b = across / len * width;
        } else {
            a = right * width;
            b = up * width;
        }
    }
    if (out.shape == SHAPE_CLOUD || out.shape == SHAPE_WISP) {
        out.extra = out.shape == SHAPE_CLOUD ? float2(r.x * 41.0, time * 0.15) : out.extra;
    }
    out.position = project(p + a * corner.x + b * corner.y, g);
    out.color = float4(color, saturate(alpha));
    return out;
}

static float puff_noise(float2 p) {
    float2 i = floor(p), f = p - i;
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(water_hash(i), water_hash(i + float2(1, 0)), f.x), mix(water_hash(i + float2(0, 1)), water_hash(i + 1.0), f.x), f.y);
}

// The result is multiplied by its alpha, so that what glows can add light instead of covering what is behind it
fragment float4 particle_fragment(ParticleVaryings in [[stage_in]]) {
    float d = length(in.uv), alpha = in.color.a, glow = 0.0;
    float3 color = in.color.rgb;
    switch (in.shape) {
        case SHAPE_STREAK:
            alpha *= (1.0 - in.uv.y * in.uv.y) * smoothstep(1.0, 0.35, abs(in.uv.x));
            break;
        case SHAPE_DOT:
            alpha *= smoothstep(1.0, 0.35, d);
            break;
        case SHAPE_FLAKE: {
            // Soft, with six short arms
            float angle = atan2(in.uv.y, in.uv.x);
            float edge = 0.88 + 0.08 * cos(angle * 6.0 + in.extra.x * 20.0) + 0.04 * cos(angle * 2.0 - in.extra.x * 31.0);
            alpha *= smoothstep(edge, edge * 0.30, d);
            break;
        }
        case SHAPE_CLOUD: {
            float2 p = in.uv * 1.9 + in.extra.x;
            float n = 0.65 * puff_noise(p + in.extra.y) + 0.35 * puff_noise(p * 2.3 - in.extra.y);
            float round = saturate(1.0 - d);
            alpha *= round * round * (3.0 - 2.0 * round) * smoothstep(0.12, 0.85, n + 0.35 * round) * 1.6;
            break;
        }
        case SHAPE_WISP: {
            float n = puff_noise(float2(in.uv.x * 2.6 - in.extra.y * 3.0 + in.extra.x, in.uv.y * 1.3 + in.extra.x)) * 0.6
                      + puff_noise(float2(in.uv.x * 7.0 - in.extra.y * 6.0, in.uv.y * 2.6) + in.extra.x) * 0.4;
            alpha *= (1.0 - in.uv.y * in.uv.y) * smoothstep(1.0, 0.2, abs(in.uv.x)) * smoothstep(0.28, 0.85, n);
            break;
        }
        case SHAPE_LEAF: {
            float half_width = 0.95 * (1.0 - in.uv.x * in.uv.x) * (1.0 - 0.35 * in.uv.x);
            float edge = half_width - abs(in.uv.y);
            if (edge <= 0.0) {
                discard_fragment();
            }
            alpha *= smoothstep(0.0, 0.12, edge);
            color *= abs(in.uv.y) < 0.07 ? 1.25 : 0.94 + 0.12 * in.uv.y;
            break;
        }
        case SHAPE_RING:
            alpha *= smoothstep(0.55, 0.8, d) * smoothstep(1.0, 0.85, d);
            break;
        case SHAPE_BUBBLE: {
            float rim = smoothstep(0.55, 0.92, d) * smoothstep(1.0, 0.93, d), shine = smoothstep(0.34, 0.10, length(in.uv - float2(-0.35, 0.40)));
            alpha *= 0.10 * smoothstep(1.0, 0.95, d) + 0.65 * rim + 0.9 * shine;
            break;
        }
        case SHAPE_HALO: {
            float halo = saturate(1.0 - d);
            alpha *= halo * halo;
            glow = 1.0;
            break;
        }
        case SHAPE_TWINKLE: {
            // Four thin rays
            float2 q = abs(in.uv);
            float rays = saturate(1.0 - q.x) * exp(-q.y * 22.0) + saturate(1.0 - q.y) * exp(-q.x * 22.0);
            alpha *= saturate(rays + smoothstep(0.30, 0.0, d));
            glow = 0.9;
            break;
        }
        case SHAPE_GLOW: {
            float core = smoothstep(0.42, 0.12, d), halo = saturate(1.0 - d);
            color = mix(color, float3(1.0, 0.93, 0.72), core * 0.7);
            alpha *= core + 0.42 * halo * halo * halo;
            glow = 0.85;
            break;
        }
    }
    if (alpha < 0.003) {
        discard_fragment();
    }
    return float4(color * alpha, alpha * (1.0 - glow));
}
)MSL";

static struct {
    MTLRenderPipelineDescriptor *desc;
    id<MTLRenderPipelineState> pipelines[3]; // [sample shift]
} particles;

static void init_particles(void) {
    NSError *error = nil;
    id<MTLLibrary> library = [mtl.device newLibraryWithSource:[NSString stringWithFormat:@"#include <metal_stdlib>\nusing namespace metal;\n%@%@", waves_source, particle_source] options:nil error:&error];
    if (library == nil) {
        fatal("shader compilation failed", error);
    }
    _Static_assert(PARTICLE_GROUPS == 8 && PARTICLE_CELLS == 64 && PARTICLE_CELL_SIZE == 56.0f, "the constants in particle_source are different");
    particles.desc = [MTLRenderPipelineDescriptor new];
    particles.desc.label = @"particles";
    particles.desc.vertexFunction = [library newFunctionWithName:@"particle_vertex"];
    particles.desc.fragmentFunction = [library newFunctionWithName:@"particle_fragment"];
    particles.desc.depthAttachmentPixelFormat = DEPTH_FORMAT;
    MTLRenderPipelineColorAttachmentDescriptor *color = particles.desc.colorAttachments[0];
    color.pixelFormat = COLOR_FORMAT;
    color.writeMask = MTLColorWriteMaskRed | MTLColorWriteMaskGreen | MTLColorWriteMaskBlue; // The alpha of the scene has another meaning
    color.blendingEnabled = YES;
    color.sourceRGBBlendFactor = MTLBlendFactorOne;
    color.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
    gCanDrawParticles = true;
}

static void draw_particle_layer(id<MTLRenderCommandEncoder> enc, enum ParticleLayer layer, float count, float size, float height, float amount) {
    static const float densities[] = { 0.4f, 1.0f, 2.0f };
    struct ParticleLayerUniforms l = { layer, size, height, amount };

    if (layer != LAYER_BURSTS && layer != LAYER_TREASURES && layer != LAYER_LEAVES) {
        count *= densities[configParticles <= 2 ? configParticles : 1];
    }
    if (count < 1.0f) {
        return;
    }
    [enc setVertexBytes:&l length:sizeof(l) atIndex:1];
    [enc drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4 instanceCount:(NSUInteger) count];
}

// Into the scene, when all the rest of it is there
static void draw_particles(void) {
    const struct SceneEffects *scene = &gSceneEffects;
    const struct SceneParticles *air = &scene->particles;
    const float back = air->halfway ? 0.5f : 0.0f; // This is the frame between two updates
    id<MTLRenderCommandEncoder> enc = mtl.encoder;
    int shift = mtl.pass_sample_shift;
    id<MTLBuffer> buffer;
    size_t offset;
    struct ParticleUniforms u;

    memset(&u, 0, sizeof(u));
    u.near = scene->near;
    u.far = scene->far;
    u.tan_half_fov = scene->tan_half_fov;
    u.aspect = (float) mtl.scene_color.width / mtl.scene_color.height;
    for (int a = 0; a < 3; a++) {
        for (int b = 0; b < 3; b++) {
            u.axes[a][b] = b == 2 ? -scene->axes[a][b] : scene->axes[a][b];
        }
        u.camera[a] = scene->camera[a];
        u.center[a] = scene->camera[a] + u.axes[a][2] * (a == 1 ? 300.0f : 740.0f);
        for (int i = 0; i < PARTICLE_GROUPS; i++) {
            u.travel[i][a] = air->travel[i][a] - air->step[i][a] * back;
            u.velocity[i][a] = air->step[i][a] * 30.0f;
        }
        u.wind[a] = air->wind[a] * 30.0f;
        u.pollen_travel[a] = air->pollen_travel[a] - (air->seconds_per_update > 0.0f ? air->pollen_step[a] * back : 0.0f);
        u.light[a] = air->light[a];
        u.tint[a] = air->tint[a];
    }
    u.camera[3] = 2.0f * scene->tan_half_fov / mtl.scene_color.height;
    u.center[3] = air->time - air->seconds_per_update * back;
    u.wind[3] = scene->wind;
    u.first_cell[0] = air->first_cell[0];
    u.first_cell[1] = air->first_cell[1];
    u.amount = air->amount;
    u.water_level = air->water_level;
    if (scene->underwater) {
        static const float waters[][3] = { { 0.10f, 0.42f, 0.78f }, { 0.10f, 0.42f, 0.78f }, { 0.06f, 0.46f, 0.52f }, { 0.05f, 0.50f, 0.62f } };
        memcpy(u.tint, waters[mtl.water], sizeof(waters[0]));
    }

    if (particles.pipelines[shift] == nil) {
        NSError *error = nil;
        particles.desc.rasterSampleCount = 1 << shift;
        particles.pipelines[shift] = [mtl.device newRenderPipelineStateWithDescriptor:particles.desc error:&error];
        if (particles.pipelines[shift] == nil) {
            fatal("pipeline creation failed", error);
        }
    }
    MTLViewport whole = { 0, 0, mtl.scene_color.width, mtl.scene_color.height, 0, 1 };
    MTLScissorRect all = { 0, 0, mtl.scene_color.width, mtl.scene_color.height };
    [enc setViewport:whole];
    [enc setScissorRect:all];
    [enc setRenderPipelineState:particles.pipelines[shift]];
    [enc setDepthStencilState:mtl.depth_states[1][0]];
    [enc setDepthBias:0.0f slopeScale:0.0f clamp:0.0f];
    [enc setVertexBytes:&u length:sizeof(u) atIndex:0];
    memcpy(allocate_vertices(sizeof(air->cells), &buffer, &offset), air->cells, sizeof(air->cells));
    [enc setVertexBuffer:buffer offset:offset atIndex:2];
    memcpy(allocate_vertices(sizeof(air->bursts), &buffer, &offset), air->bursts, sizeof(air->bursts));
    [enc setVertexBuffer:buffer offset:offset atIndex:3];
    [enc setVertexBuffer:buffer offset:offset atIndex:4]; // Until there are stars or coins
    [enc setVertexBuffer:buffer offset:offset atIndex:5]; // And leaves

    if (scene->num_treasures > 0) {
        struct SceneTreasure *to = allocate_vertices(scene->num_treasures * sizeof(*to), &buffer, &offset);
        for (int i = 0; i < scene->num_treasures; i++) {
            struct SceneTreasure treasure = scene->treasures[i];
            for (int a = 0; a < 3 && air->halfway; a++) {
                treasure.position[a] = (treasure.position[a] + treasure.last[a]) * 0.5f;
            }
            to[i] = treasure;
        }
        [enc setVertexBuffer:buffer offset:offset atIndex:4];
        draw_particle_layer(enc, LAYER_TREASURES, scene->num_treasures * 9, 2048, 1024, 1.0f);
    }

    const float amount = air->amount, blow = scene->wind;
    if (scene->underwater) {
        draw_particle_layer(enc, LAYER_SPECKS, 4200, 2048, 1024, 1.0f);
        draw_particle_layer(enc, LAYER_BUBBLES, 540, 2048, 1024, 1.0f);
    }
    switch (air->weather) {
        case SCENE_WEATHER_RAIN:
            draw_particle_layer(enc, LAYER_RAIN_MIST, 46 * amount, 4096, 1024, 1.0f);
            draw_particle_layer(enc, LAYER_RAIN, 5200 * amount, 4096, 2048, 1.0f);
            draw_particle_layer(enc, LAYER_RAIN, 7500 * amount, 2048, 1024, 1.0f);
            draw_particle_layer(enc, LAYER_RAIN_SPLASH, 9600 * amount, 2048, 1024, 1.0f);
            break;
        case SCENE_WEATHER_SNOW:
            draw_particle_layer(enc, LAYER_SNOW, 9000 * amount, 8192, 4096, 1.0f);
            draw_particle_layer(enc, LAYER_DRIFT, 520, 4096, 1024, blow * blow);
            draw_particle_layer(enc, LAYER_SNOW, 10000 * amount, 2048, 1024, 1.0f);
            break;
        case SCENE_WEATHER_SAND:
            draw_particle_layer(enc, LAYER_DUST, 70, 4096, 1024, amount);
            draw_particle_layer(enc, LAYER_DRIFT, 620, 4096, 1024, 0.35f + 0.65f * amount);
            draw_particle_layer(enc, LAYER_SAND, 9000 * amount, 2048, 1024, 1.0f);
            break;
        case SCENE_WEATHER_EMBERS:
            draw_particle_layer(enc, LAYER_EMBERS, 5200 * amount, 4096, 2048, 1.0f);
            draw_particle_layer(enc, LAYER_EMBERS, 1300 * amount, 2048, 1024, 1.0f);
            break;
        case SCENE_WEATHER_SKY:
            draw_particle_layer(enc, LAYER_WIND, 190 * amount, 4096, 2048, 1.0f);
            draw_particle_layer(enc, LAYER_DUST, 26, 4096, 2048, 0.55f);
            break;
    }
    if (air->num_leaves > 0 && !scene->underwater) {
        struct SceneLeaf *to = allocate_vertices(air->num_leaves * sizeof(*to), &buffer, &offset);
        for (int i = 0; i < air->num_leaves; i++) {
            const struct SceneLeaf *now = &air->leaf[i], *last = &air->leaf_last[i];
            to[i] = *now;
            for (int a = 0; a < 3 && air->halfway; a++) {
                to[i].position[a] = 0.5f * (now->position[a] + last->position[a]);
                to[i].turn[a] = 0.5f * (now->turn[a] + last->turn[a]);
            }
        }
        [enc setVertexBuffer:buffer offset:offset atIndex:5];
        draw_particle_layer(enc, LAYER_LEAVES, air->num_leaves, 4096, 1024, 1.0f);
    }
    if (air->leaves > 0.0f) {
        draw_particle_layer(enc, LAYER_POLLEN, 700, 2048, 1024, (1.0f - scene->wetness) * fminf(air->leaves * 2.0f, 1.0f));
    }
    for (int i = 0; i < MAX_PARTICLE_BURSTS; i++) {
        if (air->bursts[i].strength > 0.0f && air->time - air->bursts[i].start < 2.4f) {
            draw_particle_layer(enc, LAYER_BURSTS, MAX_PARTICLE_BURSTS * 72, 2048, 1024, 1.0f);
            break;
        }
    }
}
