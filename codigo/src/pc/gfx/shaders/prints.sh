// Footprints, and where he slid: the same as in effects_source of gfx_metal.m
#include "scene.sh"

// Half, with some space around the sole. 8..12 = round pound, 16..28 = slide tracks, 32+ = deep impact crater.
vec2 print_size(float kind, float side)
{
	return kind > 31.5 ? vec2(96.0, 96.0) : kind > 15.5 ? vec2(46.0, side + 26.0) : kind > 7.5 ? vec2(66.0, 62.0) : vec2(24.0, 36.0);
}

// More than 0 inside of the sole. The arch is on the inner side.
float sole(vec2 p, float side)
{
	p.x = p.x * side + 0.13 * (1.0 - p.y * p.y);
	float toes = 1.0 - length((p - vec2(0.02, 0.30)) / vec2(0.64, 0.56));
	float heel = 1.0 - length((p - vec2(0.04, -0.46)) / vec2(0.50, 0.42));
	float k = saturate(0.5 + 0.5 * (toes - heel) / 0.6);
	return mix(heel, toes, k) + 0.9 * k * (1.0 - k) - 0.04;
}
// Two halves next to each other, with an uneven edge
float behind(vec2 p, float seed)
{
	float l = length(p);
	float a = 1.0 - length((p - vec2(-0.27, 0.0)) / vec2(0.52, 0.66));
	float b = 1.0 - length((p - vec2(0.27, 0.0)) / vec2(0.52, 0.66));
	vec2 q = p / max(l, 0.001);
	float uneven = sin(q.x * 7.0 + seed) * sin(q.y * 9.0 - seed * 1.7) + 0.6 * sin(q.x * 17.0 - q.y * 13.0 + seed * 3.0);
	return max(a, b) + 0.06 * uneven * smoothstep(0.2, 0.6, l) + 0.04;
}
float print_shape(vec2 p, float side, bool is_round)
{
	return is_round ? behind(p, side) : sole(p, side);
}
// Of the ground that was stepped on: pressed down inside, pushed up around it
float print_height(vec2 p, float side, float rim, bool is_round)
{
	float f = print_shape(p, side, is_round);
	float inside = smoothstep(-0.03, 0.13, f);
	float tread = is_round ? 0.35 * falls(0.05, 0.35, f) : 0.24 * smoothstep(-0.3, 0.3, sin(p.y * 22.0)) * smoothstep(0.12, 0.25, f);
	return (tread - 1.0) * inside + rim * smoothstep(-0.38, -0.12, f) * falls(-0.12, 0.04, f);
}

float track_hash(vec2 p)
{
	p = fract(p * vec2(0.1031, 0.1030) + vec2_splat(0.13));
	p += vec2_splat(dot(p, p.yx + vec2_splat(33.33)));
	return fract((p.x + p.y) * p.x * 7.13);
}
float track_noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	f = f * f * (vec2_splat(3.0) - 2.0 * f);
	return mix(mix(track_hash(i), track_hash(i + vec2(1.0, 0.0)), f.x), mix(track_hash(i + vec2(0.0, 1.0)), track_hash(i + vec2(1.0, 1.0)), f.x), f.y);
}
// The ground after he slid over it, at x across the track and s along it. y is how much of it was touched.
vec2 track_height(float x, float s, float rim, bool feet)
{
	float uneven = 5.0 * (track_noise(vec2(s / 17.0, x > 0.0 ? 3.0 : 41.0)) - 0.5) + 2.4 * (track_noise(vec2(s / 5.0, x > 0.0 ? 9.0 : 57.0)) - 0.5);
	// How far it is from the edge, inside of it
	float f = feet ? 5.5 - abs(abs(x) - 13.0) + 0.45 * uneven : 26.0 - abs(x) + uneven;
	float inside = smoothstep(-1.0, feet ? 4.0 : 9.0, f);
	// Scratches that go with him
	float lines = 1.1 * track_noise(vec2(x / 6.5, s / 80.0)) + 0.45 * track_noise(vec2(x / 1.9 + 40.0, s / 45.0)) + 0.35 * track_noise(vec2(x / 5.0 + 90.0, s / 7.0)) - 0.95;
	float lumps = 0.55 + 0.9 * track_noise(vec2(s / 9.0, x / 6.0 + 20.0));
	float pushed = rim * lumps * smoothstep(-11.0, -5.0, f) * falls(-4.0, 1.5, f);
	return vec2((0.30 * lines - (feet ? 0.8 : 0.72 + 0.16 * cos(x * 0.12))) * inside + pushed, inside);
}

// Deep sculpted snow/sand impact crater: steep ragged cavity + chunky pushed-up collar + radial cracks
// Returns (height, hole_depth_01, bank_rim_01)
vec3 crater_profile(vec2 p, float seed)
{
	float r = length(p);
	float ang = atan2(p.y, p.x);
	float jag = 0.052 * sin(ang * 5.0 + seed * 2.1)
		+ 0.036 * cos(ang * 9.0 - seed * 3.4)
		+ 0.020 * sin(ang * 14.0 + seed * 4.7);
	float r_hole = 0.43 + jag;
	float lumps = 0.62 + 0.76 * track_noise(p * 6.8 + vec2_splat(seed * 1.9));
	float micro = (track_noise(p * 15.5 - vec2_splat(seed * 2.7)) - 0.5) * 0.24;

	// Steep sunken cavity with deep dark center pit
	float inside = smoothstep(r_hole + 0.05, r_hole - 0.14, r);
	float deep_core = smoothstep(r_hole * 0.78, 0.02, r);
	float hole_depth = saturate(inside * (0.58 + 0.42 * deep_core));

	// Thick chunky pushed-up collar of displaced snow surrounding the hole
	float bank_env = smoothstep(r_hole - 0.04, r_hole + 0.11, r) * falls(r_hole + 0.14, r_hole + 0.44, r);
	float bank = bank_env * lumps;

	// Subtle irregular radial fracture crevices radiating slightly into the snow collar
	float crack_wave = pow(0.5 + 0.5 * sin(ang * 11.0 + seed * 3.1 + 1.8 * track_noise(p * 4.0)), 6.0);
	float cracks = crack_wave * smoothstep(r_hole + 0.34, r_hole + 0.02, r) * smoothstep(r_hole - 0.06, r_hole + 0.06, r);

	float h = -1.75 * hole_depth + 1.18 * bank - 0.32 * cracks + micro * (bank_env + 0.35 * inside);
	return vec3(h, hole_depth, saturate(bank));
}

// One of five: sand, snow, grass, earth, mud
float of_kind(int kind, float sand, float snow, float grass, float earth, float mud)
{
	return kind == 0 ? sand : kind == 1 ? snow : kind == 2 ? grass : kind == 3 ? earth : mud;
}
vec3 tint_of(int kind, vec3 sand, vec3 snow, vec3 grass, vec3 mud)
{
	return kind == 0 ? sand : kind == 1 ? snow : kind == 2 ? grass : kind == 3 ? vec3(1.0, 0.95, 0.88) : mud;
}
