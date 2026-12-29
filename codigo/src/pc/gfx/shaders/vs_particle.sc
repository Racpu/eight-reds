$input a_position
$output v_part, v_part_color, v_shape

// Rain, snow, sand, embers, leaves, bubbles and what is thrown up by the player: the same as particle_vertex in gfx_metal_particles.h

#include <bgfx_shader.sh>
#include "scene.sh"
#include "particles.sh"

// The height of the ground around the camera in the first 64 rows, then bursts, stars and coins, and leaves
SAMPLER2D(s_particles, 0);

uniform vec4 u_particles[23];

#define TRAVEL(i)   u_particles[i].xyz
#define VELOCITY(i) u_particles[8 + (i)].xyz // Per second
#define CENTER      u_particles[16].xyz      // Of the boxes
#define NOW         u_particles[16].w
#define WIND_SPEED  u_particles[17].xyz
#define POLLEN      u_particles[18].xyz
#define LIGHT       u_particles[19].xyz
#define TINT        u_particles[20].xyz      // Of the sand, or of the water
#define WATER_LEVEL u_particles[20].w
#define FIRST_CELL  ivec2(u_particles[21].xy)
#define LAYER       u_particles[22].x
#define BOX_SIZE    u_particles[22].y
#define BOX_HEIGHT  u_particles[22].z
#define AMOUNT      u_particles[22].w

#define CELLS       64
#define CELL_SIZE   56.0
#define BURST_SIZE  72u
#define LOWEST      -20000.0

struct Particle
{
	vec3 p;
	vec3 a; // Half of the quad
	vec3 b;
	vec3 right;
	vec3 up;
	vec3 color;
	vec3 streak;
	float width; // Set for what turns to the camera
	float alpha;
	vec2 extra;
	float shape;
	bool lands;
};

vec4 random4(uint n)
{
	uvec4 v = uvec4(n, n ^ 0x9E3779B9u, n * 31u + 7u, n * 131u + 101u) * 1664525u + uvec4(1013904223u, 1013904223u, 1013904223u, 1013904223u);
	v.x += v.y * v.w; v.y += v.z * v.x; v.z += v.x * v.y; v.w += v.y * v.z;
	v.x ^= v.x >> 16u; v.y ^= v.y >> 16u; v.z ^= v.z >> 16u; v.w ^= v.w >> 16u;
	v.x += v.y * v.w; v.y += v.z * v.x; v.z += v.x * v.y; v.w += v.y * v.z;
	return vec4(float(v.x >> 8u), float(v.y >> 8u), float(v.z >> 8u), float(v.w >> 8u)) / 16777216.0;
}

// Height, slope along x and z, and 1 for water. Very low where it isn't known.
vec4 cell_at(vec2 p)
{
	ivec2 c = ivec2(floor(p / CELL_SIZE));
	ivec2 first = FIRST_CELL;
	if (c.x < first.x || c.y < first.y || c.x >= first.x + CELLS || c.y >= first.y + CELLS)
	{
		return vec4(2.0 * LOWEST, 0.0, 0.0, 0.0);
	}
	return texelFetch(s_particles, ivec2(c.x & (CELLS - 1), c.y & (CELLS - 1)), 0);
}
bool known(vec4 cell)
{
	return cell.x > 1.5 * LOWEST;
}
float ground_at(vec2 p)
{
	vec4 cell = cell_at(p);
	vec2 off = p - (floor(p / CELL_SIZE) + vec2_splat(0.5)) * CELL_SIZE;
	return known(cell) ? cell.x + dot(clamp(cell.yz, vec2_splat(-1.5), vec2_splat(1.5)), off) : LOWEST;
}
vec4 item(int i)
{
	return texelFetch(s_particles, ivec2(i % CELLS, CELLS + i / CELLS), 0);
}

// The box is always around the camera, and what leaves it on one side comes in on the other
vec3 in_box(vec3 random, vec3 travel)
{
	vec3 size = vec3(BOX_SIZE, BOX_HEIGHT, BOX_SIZE);
	vec3 corner = CENTER - 0.5 * size;
	return corner + fract(random + (travel - corner) / size) * size;
}
float in_front(vec3 p)
{
	return dot(p - CAMERA, vec3(AXIS_X.z, AXIS_Y.z, AXIS_Z.z));
}

bool splash_at(inout Particle o, uint n, vec4 q)
{
	// Drops that jump up where the rain lands, and a ring
	uint splash = n / 4u;
	uint part = n % 4u;
	vec4 s = random4(splash * 3u + 11u);
	float t = NOW * (3.0 + s.w) + s.z * 7.0;
	float turn = floor(t);
	float age = t - turn;
	vec4 place = random4(splash * 3u + 12u + uint(turn) * 7919u);
	vec3 at = in_box(vec3(place.x, 0.5, place.y), vec3_splat(0.0));
	vec4 cell = cell_at(at.xz);
	if (cell.x < -15000.0 || (part == 0u && cell.w > 0.0))
	{
		return false;
	}
	at.y = ground_at(at.xz) + 1.5;
	if (part == 0u)
	{
		vec2 slope = clamp(cell.yz, vec2_splat(-1.5), vec2_splat(1.5));
		// Expanding impact rings only form on flat wet ground, never sideways on steep rocks or tilted bridges
		float level = smoothstep(0.22, 0.05, length(cell.yz));
		if (level <= 0.01)
		{
			return false;
		}
		float radius = 2.0 + 11.0 * age;
		o.a = vec3(1.0, slope.x, 0.0) * radius;
		o.b = vec3(0.0, slope.y, 1.0) * radius;
		o.shape = SHAPE_RING;
		o.alpha = 0.28 * level * (1.0 - age);
		o.p = at;
	}
	else
	{
		float angle = (place.z + float(part) / 3.0) * 6.2832;
		float out_speed = 16.0 + 26.0 * q.x;
		float up_speed = 20.0 + 26.0 * q.y;
		o.p = at + vec3(cos(angle) * out_speed * age, up_speed * age * (1.0 - age) * 1.6, sin(angle) * out_speed * age) * 0.55;
		o.width = 0.7 + 0.6 * q.z;
		o.alpha = 0.7 * (1.0 - age * age);
	}
	o.color = vec3(0.86, 0.91, 0.97) * LIGHT;
	return true;
}

// Snow or sand that the wind blows over the ground
bool drift_at(inout Particle o, vec4 r, vec4 q)
{
	vec3 p = in_box(vec3(r.x, 0.5, r.z), TRAVEL(7) * vec3(1.0, 0.0, 1.0));
	vec2 f = p.xz / CELL_SIZE - vec2_splat(0.5);
	vec2 i = floor(f);
	f -= i;
	vec4 h0 = cell_at((i + vec2(0.5, 0.5)) * CELL_SIZE);
	vec4 h1 = cell_at((i + vec2(1.5, 0.5)) * CELL_SIZE);
	vec4 h2 = cell_at((i + vec2(0.5, 1.5)) * CELL_SIZE);
	vec4 h3 = cell_at((i + vec2(1.5, 1.5)) * CELL_SIZE);
	vec3 along = vec3(WIND_SPEED.x, 0.0, WIND_SPEED.z);
	float speed = length(along);
	float low = min(min(h0.x, h1.x), min(h2.x, h3.x));
	float high = max(max(h0.x, h1.x), max(h2.x, h3.x));
	if (low < 1.5 * LOWEST || h0.w + h1.w + h2.w + h3.w > 0.0 || speed < 1.0)
	{
		return false;
	}
	along /= speed;
	vec2 rise = vec2(mix(h1.x - h0.x, h3.x - h2.x, f.y), mix(h2.x - h0.x, h3.x - h1.x, f.x)) / CELL_SIZE;
	along.y = dot(rise, along.xz);
	p.y = mix(mix(h0.x, h1.x, f.x), mix(h2.x, h3.x, f.x), f.y) + 5.0 + 24.0 * r.w * r.w;
	o.p = p;
	o.a = along * (70.0 + 110.0 * q.x);
	o.b = vec3(0.0, 1.0, 0.0) * (7.0 + 13.0 * q.y);
	float phase = fract(NOW * (0.25 + 0.2 * q.z) + q.w);
	o.alpha = AMOUNT * 0.72 * sin(phase * 3.1416) * saturate(2.2 - (high - low) / 34.0);
	o.color = mix(TINT, vec3_splat(1.0), 0.45) * LIGHT;
	o.shape = SHAPE_WISP;
	o.extra = vec2(q.w * 37.0, phase);
	return true;
}

bool leaf_at(inout Particle o, uint n)
{
	vec4 l0 = item(320 + 3 * int(n));
	vec4 l1 = item(321 + 3 * int(n));
	vec4 l2 = item(322 + 3 * int(n));
	float lies = l1.w;
	float s = l0.w * (1.0 + 0.30 * lies);
	float u = l2.x;
	float v = l2.y;
	if (s <= 0.0)
	{
		return false;
	}
	o.p = l0.xyz;
	vec3 normal = normalize(vec3(sin(u) * cos(v), cos(u) * 0.8 + 0.25, sin(v)));
	normal = normalize(mix(normal * (normal.y < 0.0 && lies >= 0.5 ? -1.0 : 1.0), l1.xyz, lies));
	vec3 x = normalize(cross(normal, vec3(sin(l2.z), 0.3 * (1.0 - lies), cos(l2.z))));
	s *= smoothstep(30.0, 210.0, in_front(o.p)); // Never large and blurred in front of everything
	o.a = x * s;
	o.b = cross(normal, x) * s * 0.52;
	int kind = int(l2.w + 0.5);
	vec3 color = kind == 0 ? vec3(0.34, 0.50, 0.14) : kind == 1 ? vec3(0.27, 0.42, 0.13) : kind == 2 ? vec3(0.52, 0.55, 0.18) : kind == 3 ? vec3(0.66, 0.42, 0.13)
		: kind == 4 ? vec3(0.78, 0.58, 0.18) : kind == 5 ? vec3(0.64, 0.29, 0.10) : vec3(0.50, 0.31, 0.14);
	float shine = abs(dot(normal, normalize(vec3(0.48, 0.74, 0.47))));
	o.color = color * (0.62 + 0.7 * shine) * LIGHT;
	o.shape = SHAPE_LEAF;
	return true;
}

bool burst_at(inout Particle o, uint n)
{
	int burst = int(n / BURST_SIZE);
	uint part = n % BURST_SIZE;
	vec4 place = item(2 * burst);
	vec4 more = item(2 * burst + 1);
	vec3 start = place.xyz;
	int kind = int(more.y + 0.5);
	float age = NOW - place.w;
	float strength = more.x;
	uint seed = uint(fract(place.w) * 65536.0) * 577u;
	vec4 r = random4(n * 2u + seed);
	vec4 q = random4(n * 2u + 1u + seed);
	if (strength <= 0.0 || age < 0.0 || float(part) > 72.0 * min(0.25 + 0.75 * strength, 1.0))
	{
		return false;
	}
	if (kind == 4)
	{
		// Below waterfalls
		float life = 1.3 + 1.0 * r.y;
		float t = age / life;
		if (t >= 1.0 || part % 5u != 0u)
		{
			return false;
		}
		o.p = start + vec3((r.x - 0.5) * 520.0 * strength, (20.0 + 150.0 * r.w) * (1.0 - exp(-1.6 * age)), (r.z - 0.5) * 520.0 * strength);
		o.p += WIND_SPEED * age * 0.3;
		o.width = (60.0 + 70.0 * q.x) * (0.6 + 0.8 * t);
		o.alpha = 0.20 * sin(t * 3.1416);
		o.color = vec3(0.92, 0.96, 1.0) * LIGHT;
		o.shape = SHAPE_CLOUD;
		return true;
	}
	float angle = r.x * 6.2832;
	vec3 direction = vec3(cos(angle), 0.0, sin(angle));
	if (kind == 6)
	{
		// Torn blades of grass that turn while they fall, and a few crumbs of earth
		float life = 0.9 + 0.7 * r.y;
		float t = age / life;
		if (t >= 1.0 || part % 4u == 3u)
		{
			return false;
		}
		float drag = (1.0 - exp(-2.6 * age)) / 2.6;
		o.p = start + direction * (26.0 + (60.0 + 190.0 * r.z) * drag);
		o.p.y += (260.0 + 330.0 * r.w) * drag * min(strength, 1.3) - 190.0 * age * age + 4.0;
		o.p += WIND_SPEED * age * 0.3;
		if (o.p.y < start.y + 1.0)
		{
			return false;
		}
		o.alpha = 1.0 - t * t * t;
		if (part % 9u == 0u)
		{
			o.width = 1.2 + 1.4 * q.x;
			o.color = vec3(0.36, 0.25, 0.14) * LIGHT;
			return true;
		}
		float u = age * (5.0 + 7.0 * q.x) + r.w * 40.0;
		float v = age * (4.0 + 5.0 * q.y) + q.w * 6.28;
		float s = (6.0 + 5.0 * q.z) * smoothstep(30.0, 210.0, in_front(o.p));
		vec3 normal = normalize(vec3(sin(u) * cos(v), cos(u) * 0.8 + 0.25, sin(v)));
		vec3 x = normalize(cross(normal, vec3(sin(u * 0.4), 0.3, cos(u * 0.4))));
		o.a = x * s;
		o.b = cross(normal, x) * s * 0.24;
		o.color = mix(vec3(0.13, 0.42, 0.06), vec3(0.32, 0.66, 0.13), q.y) * (0.75 + 0.45 * abs(normal.y)) * LIGHT;
		o.shape = SHAPE_LEAF;
		return true;
	}
	if (kind == 7)
	{
		// Soft rising cold breath vapor cloud (gentle curling mist, no snow grains)
		if (part >= 14u)
		{
			return false;
		}
		float life = 0.85 + 0.55 * r.y;
		float t = age / life;
		if (t >= 1.0)
		{
			return false;
		}
		float drag = (1.0 - exp(-2.2 * age)) / 2.2;
		o.p = start + direction * (6.0 + 26.0 * r.z * drag) * sqrt(strength);
		o.p.y += (24.0 + 38.0 * r.w) * drag + 8.0 * age;
		o.p += WIND_SPEED * age * 0.45;
		o.width = (8.0 + 16.0 * t) * (0.65 + 0.55 * q.x) * sqrt(max(strength, 0.25));
		o.color = vec3(0.92, 0.96, 1.0) * LIGHT;
		o.alpha = sin(t * 3.14159) * (1.0 - 0.55 * t) * 0.24;
		o.shape = SHAPE_CLOUD;
		return true;
	}
	if (kind == 8)
	{
		// Volcanic skid ash & glowing cinder wisps (LLL, BitFS, Bowser 2)
		if (part >= 24u)
		{
			return false;
		}
		float life = 0.65 + 0.50 * r.y;
		float t = age / life;
		if (t >= 1.0)
		{
			return false;
		}
		float drag = (1.0 - exp(-2.8 * age)) / 2.8;
		o.p = start + direction * (10.0 + 75.0 * r.z * drag) * sqrt(strength);
		o.p.y += (32.0 + 68.0 * r.w) * drag + 4.0;
		o.p += WIND_SPEED * age * 0.35;
		bool ember = part % 5u == 0u;
		o.width = ember ? (1.4 + 1.8 * q.x) : (10.0 + 18.0 * t) * (0.6 + 0.6 * q.x) * sqrt(strength);
		o.color = ember ? vec3(1.0, 0.48, 0.12) : (vec3(0.32, 0.28, 0.26) * LIGHT);
		o.alpha = (1.0 - t) * (ember ? 0.92 : 0.34);
		o.shape = ember ? SHAPE_GLOW : SHAPE_CLOUD;
		return true;
	}
	if (kind == 9)
	{
		// Shimmering iridescent mini soap-bubbles & fine water-mist spray from water-bomb launches, bounces & bursts!
		if (part >= 54u)
		{
			return false;
		}
		bool is_mist = (part % 3u == 0u);
		float life = is_mist ? (0.42 + 0.34 * r.y) : (0.78 + 0.76 * r.y);
		float t = age / life;
		if (t >= 1.0)
		{
			return false;
		}
		float s_root = sqrt(max(strength, 0.35));
		if (is_mist)
		{
			float radial = (65.0 + 185.0 * r.z) * s_root;
			float upward = (115.0 + 260.0 * r.w) * s_root;
			vec3 v = direction * radial + vec3(0.0, upward, 0.0);
			o.p = start + v * age - vec3(0.0, 620.0 * age * age, 0.0) + WIND_SPEED * age * 0.25;
			o.width = (1.6 + 2.4 * q.x) * s_root * (1.0 - 0.35 * t);
			o.color = vec3(0.86, 0.96, 1.0) * LIGHT;
			o.alpha = (1.0 - t * t) * 0.78;
			o.shape = SHAPE_DOT;
			return true;
		}
		// Buoyant iridescent soap bubbles popping outward then gently floating upward in the breeze!
		float drag = (1.0 - exp(-2.5 * age)) / 2.5;
		float radial = (42.0 + 145.0 * r.z) * s_root;
		float upward = (38.0 + 135.0 * r.w) * s_root;
		o.p = start + direction * (14.0 + radial * drag) + vec3(0.0, upward * drag + 34.0 * age, 0.0);
		o.p.x += sin(NOW * (2.6 + 2.0 * q.y) + r.w * 6.2832) * (10.0 + 14.0 * q.z) * t;
		o.p.z += cos(NOW * (2.3 + 1.8 * q.w) + q.x * 6.2832) * (10.0 + 14.0 * q.z) * t;
		o.p += WIND_SPEED * age * 0.55;
		float pop_in = smoothstep(0.0, 0.12, t);
		float pop_out = 1.0 - smoothstep(0.82, 1.0, t);
		o.width = (4.8 + 10.5 * q.x * q.x) * s_root * (0.65 + 0.35 * pop_in) * (1.0 + 0.18 * smoothstep(0.82, 1.0, t));
		o.color = mix(vec3(0.84, 0.96, 1.0), vec3(0.98, 0.94, 1.0), q.y) * max(LIGHT, vec3_splat(0.45));
		o.alpha = 0.88 * pop_in * pop_out;
		o.shape = SHAPE_BUBBLE;
		o.extra = vec2(1.0, r.w * 6.2832 + NOW * 1.4);
		return true;
	}
	if (kind == 10)
	{
		// Dramatic deep-snow plunge impact: billowing powder shockwave ring + high-arcing snow clumps & flakes!
		bool cloud = (part % 3u == 0u);
		float life = cloud ? (0.85 + 0.60 * r.y) : (0.72 + 0.65 * r.y);
		float t = age / life;
		if (t >= 1.0)
		{
			return false;
		}
		float s_root = sqrt(max(strength, 0.5));
		if (cloud)
		{
			float drag = (1.0 - exp(-2.8 * age)) / 2.8;
			float radial = (72.0 + 185.0 * r.z) * s_root;
			float upward = (42.0 + 115.0 * r.w) * s_root;
			o.p = start + direction * (20.0 + radial * drag) + vec3(0.0, upward * drag + 8.0, 0.0) + WIND_SPEED * age * 0.40;
			o.width = (22.0 + 28.0 * t) * (0.65 + 0.60 * q.x) * s_root;
			o.color = mix(vec3(0.86, 0.93, 1.0), vec3(1.0, 1.0, 1.0), q.y) * LIGHT;
			o.alpha = sin(t * 3.14159) * (1.0 - 0.35 * t) * 0.52;
			o.shape = SHAPE_CLOUD;
			o.extra = vec2(r.w * 10.0, age * 0.35);
			return true;
		}
		float radial = (55.0 + 215.0 * r.z) * s_root;
		float upward = (195.0 + 420.0 * r.w) * s_root;
		vec3 v = direction * radial + vec3(0.0, upward, 0.0);
		o.p = start + direction * (14.0 + 18.0 * q.x) + v * age - vec3(0.0, 560.0 * age * age, 0.0) + WIND_SPEED * age * 0.32;
		if (o.p.y < start.y - 4.0)
		{
			return false;
		}
		bool clump = (part % 5u == 1u);
		o.width = (clump ? (3.2 + 3.4 * q.x) : (1.8 + 2.8 * q.x)) * s_root * (1.0 - 0.25 * t);
		float ang = q.w * 6.2832 + age * (3.2 + 3.5 * q.y);
		vec3 rx = o.right * cos(ang) + o.up * sin(ang);
		vec3 ry = o.up * cos(ang) - o.right * sin(ang);
		o.right = rx;
		o.up = ry;
		o.color = mix(vec3(0.88, 0.95, 1.0), vec3(1.0, 1.0, 1.0), q.z) * LIGHT;
		o.alpha = (1.0 - t * t) * (clump ? 0.95 : 0.88);
		o.shape = clump ? SHAPE_DOT : SHAPE_FLAKE;
		o.extra.x = r.w;
		return true;
	}
	if (kind == 11)
	{
		// Triumphant upward snow fountain erupting out of the crater as Mario pops free!
		bool cloud = (part % 3u == 0u);
		float life = cloud ? (0.80 + 0.55 * r.y) : (0.90 + 0.80 * r.y);
		float t = age / life;
		if (t >= 1.0)
		{
			return false;
		}
		float s_root = sqrt(max(strength, 0.5));
		if (cloud)
		{
			float drag = (1.0 - exp(-2.4 * age)) / 2.4;
			float radial = (22.0 + 78.0 * r.z) * s_root;
			float upward = (110.0 + 225.0 * r.w) * s_root;
			o.p = start + direction * (10.0 + radial * drag) + vec3(0.0, upward * drag + 12.0, 0.0) + WIND_SPEED * age * 0.45;
			o.width = (18.0 + 26.0 * t) * (0.65 + 0.55 * q.x) * s_root;
			o.color = mix(vec3(0.88, 0.95, 1.0), vec3(1.0, 1.0, 1.0), q.y) * LIGHT;
			o.alpha = sin(t * 3.14159) * (1.0 - 0.35 * t) * 0.48;
			o.shape = SHAPE_CLOUD;
			o.extra = vec2(r.w * 10.0, age * 0.40);
			return true;
		}
		// Tight vertical geyser of spinning crystalline snowflakes that flutter down gently
		float drag = (1.0 - exp(-1.55 * age)) / 1.55;
		float radial = (28.0 + 125.0 * r.z) * s_root;
		float upward = (260.0 + 490.0 * r.w) * s_root;
		o.p = start + direction * (8.0 + radial * drag) + vec3(0.0, upward * drag - 265.0 * age * age + 10.0, 0.0) + WIND_SPEED * age * 0.50;
		o.p.x += sin(NOW * (2.5 + 2.0 * q.y) + r.w * 6.2832) * 12.0 * t;
		o.p.z += cos(NOW * (2.2 + 1.8 * q.w) + q.x * 6.2832) * 12.0 * t;
		if (o.p.y < start.y - 4.0)
		{
			return false;
		}
		o.width = (2.0 + 3.4 * q.x) * s_root * (1.0 - 0.20 * t);
		float ang = q.w * 6.2832 + age * (4.0 + 3.8 * q.y);
		vec3 rx = o.right * cos(ang) + o.up * sin(ang);
		vec3 ry = o.up * cos(ang) - o.right * sin(ang);
		o.right = rx;
		o.up = ry;
		o.color = mix(vec3(0.88, 0.96, 1.0), vec3(1.0, 1.0, 1.0), q.z) * LIGHT;
		o.alpha = (1.0 - t * t) * 0.92;
		o.shape = SHAPE_FLAKE;
		o.extra.x = r.w;
		return true;
	}
	bool mud = kind == 5;
	bool liquid = kind == 0 || mud;
	float life = (liquid ? 0.55 : 0.75) + 0.55 * r.y;
	float t = age / life;
	if (t >= 1.0)
	{
		return false;
	}
	if (liquid && part % 9u != 0u)
	{
		// Glistening water jets & droplets arcing outward in a radial crown (extra dramatic on ground pounds)
		float radial = (mud ? 50.0 + 185.0 * r.z : 62.0 + 230.0 * r.z) * sqrt(strength);
		float upward = (mud ? 190.0 + 400.0 * r.w : 215.0 + 475.0 * r.w) * sqrt(strength);
		vec3 v = direction * radial + vec3(0.0, upward, 0.0);
		o.p = start + direction * (16.0 + 16.0 * q.x) * min(strength, 1.8) + v * age - vec3(0.0, 760.0 * age * age, 0.0);
		if (o.p.y < start.y - 2.0)
		{
			return false;
		}
		o.streak = (v - vec3(0.0, 1520.0 * age, 0.0)) * (mud ? 0.018 : 0.023);
		o.width = (mud ? 1.0 + 1.9 * q.y * q.y : 1.25 + 2.25 * q.y * q.y) * (1.0 + (mud ? 1.5 : 0.95) * max(strength - 0.65, 0.0));
		o.color = (mud ? mix(vec3(0.24, 0.15, 0.08), vec3(0.36, 0.24, 0.14), q.z) : mix(vec3(0.84, 0.93, 1.0), vec3_splat(1.0), q.z)) * LIGHT;
		o.alpha = (mud ? 0.85 : 0.92) * (1.0 - t * t);
		o.shape = SHAPE_STREAK;
		return true;
	}
	// Spray, powder or dust (for strong water impacts, also draws an expanding splash ring right on the puddle)
	if (!mud && liquid && part == 0u && strength > 0.65)
	{
		float radius = (18.0 + 145.0 * t) * sqrt(min(strength, 1.8));
		o.p = start + vec3(0.0, 2.2, 0.0);
		o.a = vec3(1.0, 0.0, 0.0) * radius;
		o.b = vec3(0.0, 0.0, 1.0) * radius;
		o.color = vec3(0.90, 0.96, 1.0) * LIGHT;
		o.alpha = 0.55 * (1.0 - t) * (1.0 - t);
		o.shape = SHAPE_RING;
		return true;
	}
	float spread = liquid ? 110.0 : 62.0;
	o.p = start + direction * (12.0 + spread * (0.4 + 0.6 * r.z) * (1.0 - exp(-3.0 * age))) * sqrt(strength);
	o.p.y += (liquid ? 72.0 : 34.0) * r.w * strength * (1.0 - exp(-3.5 * age)) + 3.0;
	o.p += WIND_SPEED * age * 0.25;
	bool grain = !liquid && part % 3u != 0u;
	o.width = grain ? 0.8 + 1.3 * q.x : (liquid ? 19.0 : 9.0) * (0.6 + 0.6 * q.x) * (0.5 + 1.4 * t) * sqrt(strength);
	if (grain)
	{
		o.p.y += 46.0 * r.w * age * strength * 2.0 - 190.0 * age * age;
		if (o.p.y < start.y)
		{
			return false;
		}
	}
	o.color = (kind == 2 ? vec3(0.86, 0.72, 0.50) : mud ? vec3(0.34, 0.24, 0.15) : kind == 3 ? vec3(0.52, 0.42, 0.31) : vec3(0.94, 0.98, 1.0)) * LIGHT;
	o.alpha = (1.0 - t) * (grain ? 0.8 : liquid ? (mud ? 0.24 : 0.30) : 0.26);
	o.shape = grain ? SHAPE_DOT : SHAPE_CLOUD;
	return true;
}

// A faint light around stars and coins, and small sparks on them
bool treasure_at(inout Particle o, uint n)
{
	int treasure = int(n / 9u);
	uint part = n % 9u;
	vec4 place = item(64 + 2 * treasure);
	int kind = int(item(65 + 2 * treasure).x + 0.5);
	bool star = kind == 0;
	vec3 color = star ? vec3(0.98, 0.74, 0.10) : kind == 1 ? vec3(0.96, 0.70, 0.10) : kind == 2 ? vec3(0.14, 0.42, 0.96) : vec3(0.92, 0.12, 0.08);
	vec3 middle = place.xyz;
	float radius = place.w;
	vec3 to_camera = CAMERA - middle;
	float away = length(to_camera);
	float reach = star ? 7000.0 : 3600.0;
	to_camera /= max(away, 1.0);
	o.alpha = falls(0.6 * reach, reach, away);
	vec4 r = random4(n * 7u + 11u);
	if (o.alpha <= 0.0 || (part > 3u && !star))
	{
		return false;
	}
	if (part == 0u)
	{
		float swell = sin(NOW * 2.0 + r.x * 6.28);
		o.p = middle - to_camera * radius * 0.9;
		o.width = radius * (star ? 3.0 : 2.4) * (1.0 + 0.06 * swell);
		o.alpha *= (star ? 0.72 : 0.44) * (0.88 + 0.12 * swell);
		o.color = color;
		o.shape = SHAPE_HALO;
		return true;
	}
	float turns = NOW / (1.0 + 0.8 * r.x) + r.y * 7.0;
	float t = fract(turns);
	r = random4(n * 7u + uint(floor(turns)) * 7919u);
	if (r.w > (star ? 0.85 : 0.62))
	{
		return false;
	}
	vec3 way = normalize(r.xyz - vec3_splat(0.499));
	way *= dot(way, to_camera) < 0.0 ? -1.0 : 1.0;
	o.p = middle + way * radius * (star ? 1.05 : 0.95) + to_camera * radius * 0.35;
	o.p.y += 10.0 * t;
	float shown = sin(t * 3.1416);
	o.width = radius * (star ? 0.31 : 0.35) * (0.6 + 0.6 * r.y) * shown;
	o.alpha *= shown;
	o.color = mix(color, vec3_splat(1.0), 0.6);
	o.shape = SHAPE_TWINKLE;
	return true;
}

// What just moves through the box
bool other_at(inout Particle o, uint n, vec4 r, vec4 q)
{
	int layer = int(LAYER + 0.5);
	int group = int(n % 8u);
	vec3 travel = TRAVEL(group);
	vec3 velocity = VELOCITY(group);
	bool seen_there = true;
	if (layer == LAYER_RAIN)
	{
		o.p = in_box(r.xyz, travel);
		o.streak = velocity * (0.024 + 0.012 * r.w);
		o.width = 0.55 + 0.35 * q.x;
		o.color = vec3(0.80, 0.86, 0.94) * LIGHT;
		o.alpha = 0.42 + 0.22 * q.y;
		o.shape = SHAPE_STREAK;
		o.lands = true;
	}
	else if (layer == LAYER_RAIN_MIST)
	{
		// Curtains of finer drops
		o.p = in_box(r.xyz, travel * vec3(1.0, 0.25, 1.0));
		o.width = 260.0 + 220.0 * r.w;
		o.color = vec3(0.74, 0.80, 0.87) * LIGHT;
		o.alpha = 0.085;
		o.shape = SHAPE_CLOUD;
	}
	else if (layer == LAYER_SNOW)
	{
		// Multi-scale realistic snow: fine airy powder motes + delicate tumbling 6-point ice crystals with helical wind drift
		float flutter = 0.55 + 1.15 * q.x;
		float swing = 8.0 + 18.0 * q.y;
		o.p = in_box(r.xyz, travel);
		o.p += vec3(sin(NOW * flutter + r.w * 6.28) + 0.35 * cos(NOW * flutter * 0.55 + q.y * 6.28),
		            0.32 * sin(NOW * flutter * 1.6 + q.z * 6.28),
		            cos(NOW * flutter * 0.83 + q.w * 6.28)) * swing;
		float flake_size = BOX_SIZE > 3000.0
			? (2.6 + 3.4 * r.w * r.w)
			: (1.05 + 2.95 * r.w * r.w * r.w + 0.75 * q.z);
		o.width = flake_size;
		float angle = q.w * 6.28 + NOW * (q.x - 0.5) * 2.6;
		vec3 x = o.right * cos(angle) + o.up * sin(angle);
		vec3 y = o.up * cos(angle) - o.right * sin(angle);
		o.right = x;
		o.up = y;
		float glint = 0.88 + 0.20 * pow(0.5 + 0.5 * sin(NOW * (2.5 + 3.0 * q.x) + r.w * 19.0), 4.0);
		o.color = mix(vec3(0.86, 0.93, 1.0), vec3(1.0, 1.0, 1.0), q.z) * LIGHT * glint;
		o.alpha = (0.58 + 0.34 * smoothstep(0.1, 0.85, r.w)) * smoothstep(38.0, 145.0, in_front(o.p));
		o.shape = SHAPE_FLAKE;
		o.extra.x = r.w;
		o.lands = true;
	}
	else if (layer == LAYER_SAND)
	{
		o.p = in_box(r.xyz, travel);
		o.p.y += 7.0 * sin(NOW * (2.0 + 3.0 * q.x) + r.w * 6.28);
		o.streak = velocity * 0.020;
		o.width = 0.6 + 0.8 * q.x * q.x;
		o.color = (q.y < 0.35 ? TINT * 0.62 : mix(TINT, vec3(1.0, 0.94, 0.80), 0.6)) * LIGHT;
		o.alpha = 0.80;
		o.shape = SHAPE_STREAK;
		o.lands = true;
	}
	else if (layer == LAYER_DUST)
	{
		o.p = in_box(r.xyz, travel);
		o.width = 190.0 + 260.0 * r.w;
		o.color = TINT * LIGHT;
		o.alpha = 0.24 * AMOUNT;
		o.shape = SHAPE_CLOUD;
	}
	else if (layer == LAYER_EMBERS)
	{
		o.p = in_box(r.xyz, travel);
		o.p += vec3(sin(NOW * 1.3 + r.w * 6.28), 0.0, cos(NOW * 1.1 + q.x * 6.28)) * (10.0 + 18.0 * q.y);
		float life = fract(NOW * (0.13 + 0.12 * q.z) + q.w);
		float fade = saturate(life * 8.0) * (1.0 - life);
		if (n % 3u == 0u)
		{
			o.width = 1.4 + 2.6 * r.w;
			o.color = vec3(0.20, 0.18, 0.17);
			o.alpha = 0.75 * fade;
			o.shape = SHAPE_FLAKE;
			o.extra.x = r.w;
		}
		else
		{
			float flicker = 0.7 + 0.3 * sin(NOW * (9.0 + 8.0 * q.x) + r.w * 6.28);
			o.width = (4.6 + 5.5 * r.w * r.w) * (0.6 + 0.4 * fade);
			o.color = mix(vec3(1.0, 0.24, 0.03), vec3(1.0, 0.66, 0.22), fade) * flicker;
			o.alpha = saturate(fade * 2.0);
			o.shape = SHAPE_GLOW;
		}
	}
	else if (layer == LAYER_WIND)
	{
		// Long thin threads of air
		float life = fract(NOW * (0.5 + 0.4 * q.x) + q.y);
		if (AMOUNT < 0.99)
		{
			// Subtle translucent breeze threads accompanying leaf wind gusts in outdoor levels
			float speed = length(WIND_SPEED.xz);
			if (speed < 1.0)
			{
				return false;
			}
			vec3 dir = vec3(WIND_SPEED.x, 0.0, WIND_SPEED.z) / speed;
			vec3 b_vel = dir * (250.0 + 170.0 * q.z);
			o.p = in_box(r.xyz, dir * (NOW * (230.0 + 130.0 * q.x)));
			o.p.y += sin(NOW * (2.2 + 1.5 * q.w) + r.w * 6.28) * 18.0;
			o.streak = b_vel * (0.28 + 0.18 * q.z);
			o.width = 0.85 + 0.70 * r.w;
			o.color = vec3(0.92, 0.96, 1.0) * LIGHT;
			o.alpha = 0.20 * AMOUNT * sin(life * 3.1416);
			o.shape = SHAPE_STREAK;
			o.lands = true;
		}
		else
		{
			o.p = in_box(r.xyz, travel);
			o.streak = velocity * (0.22 + 0.16 * q.z);
			o.width = 1.0 + 0.9 * r.w;
			o.alpha = 0.50 * sin(life * 3.1416);
			o.shape = SHAPE_STREAK;
		}
	}
	else if (layer == LAYER_POLLEN)
	{
		o.p = in_box(r.xyz, POLLEN);
		o.p += vec3(sin(NOW * 0.31 + r.w * 6.28), sin(NOW * 0.23 + q.x * 6.28), cos(NOW * 0.27 + q.y * 6.28)) * 32.0;
		o.width = 0.9 + 1.1 * q.z * q.z;
		o.alpha = 0.55 * AMOUNT * (0.6 + 0.4 * sin(NOW * (0.8 + q.w) + r.w * 20.0));
		o.color = vec3(1.0, 0.97, 0.84) * LIGHT;
		o.lands = true;
	}
	else if (layer == LAYER_SPECKS)
	{
		// Sunlit drifting underwater plankton & marine-snow motes
		int slow = int(n % 6u);
		o.p = in_box(r.xyz, TRAVEL(slow));
		o.p += vec3(sin(NOW * 0.26 + r.w * 6.28), sin(NOW * 0.21 + q.x * 6.28), cos(NOW * 0.23 + q.y * 6.28)) * 30.0;
		float shimmer = 0.62 + 0.38 * sin(NOW * (1.1 + q.w * 1.4) + r.w * 18.0);
		o.width = (1.1 + 2.5 * q.z * q.z * q.z) * (0.85 + 0.25 * shimmer);
		o.color = mix(TINT, vec3(0.84, 0.98, 1.0), 0.68) * (0.85 + 0.30 * shimmer);
		o.alpha = 0.84 * (0.48 + 0.52 * q.w) * shimmer;
		seen_there = o.p.y <= WATER_LEVEL - 4.0;
	}
	else
	{
		// Bubbles, in columns, as they come out of the ground in some places
		int fast = 6 + int((n / 9u) % 2u);
		vec4 column = random4((n / 9u) * 5u + 3u);
		o.p = in_box(vec3(column.x, r.y, column.z), TRAVEL(fast) * vec3(0.0, 1.0, 0.0));
		o.p.xz += (r.xz - vec2_splat(0.5)) * 60.0 + vec2(sin(NOW * 2.6 + r.w * 6.28), cos(NOW * 2.2 + q.x * 6.28)) * (3.0 + 5.0 * q.y);
		o.width = 1.4 + 4.6 * q.z * q.z;
		o.color = mix(TINT, vec3(0.90, 0.98, 1.0), 0.75);
		o.alpha = 0.8;
		o.shape = SHAPE_BUBBLE;
		seen_there = o.p.y <= WATER_LEVEL - 6.0;
	}
	return seen_there;
}

// The rest is the same for all of them. Returns whether it is seen at all.
bool finished(inout Particle o, vec4 r)
{
	if (o.lands && o.p.y < ground_at(o.p.xz))
	{
		return false;
	}
	// Nothing pops up at the sides of the box, or right in front of the camera
	vec3 rel = o.p - CAMERA;
	float depth = in_front(o.p);
	if (depth < 12.0)
	{
		return false;
	}
	bool large = o.shape == SHAPE_CLOUD;
	int layer = int(LAYER + 0.5);
	if (layer != LAYER_BURSTS && layer != LAYER_TREASURES && layer != LAYER_LEAVES)
	{
		vec2 side = abs(o.p.xz - CENTER.xz) / (0.5 * BOX_SIZE);
		o.alpha *= falls(0.80, 1.0, max(side.x, side.y));
	}
	o.alpha *= large ? smoothstep(60.0, 420.0, depth) : smoothstep(14.0, 110.0, depth);
	if (o.width > 0.0)
	{
		// Thinner than a pixel means fainter instead
		float least = 0.62 * PIXEL * depth;
		if (o.width < least)
		{
			o.alpha *= pow(o.width / least, 1.3);
			o.width = least;
		}
		// What is very near is out of focus
		if (!large)
		{
			float blurred = saturate(1.0 - depth / 260.0);
			o.alpha *= 1.0 - 0.6 * blurred;
			o.width *= 1.0 + 0.6 * blurred;
		}
		if (o.shape == SHAPE_STREAK)
		{
			vec3 across = cross(o.streak, rel);
			float len = length(across);
			if (len < 0.001)
			{
				return false;
			}
			o.a = o.streak * 0.5 + normalize(o.streak) * o.width;
			o.b = across / len * o.width;
		}
		else
		{
			o.a = o.right * o.width;
			o.b = o.up * o.width;
		}
	}
	if (large)
	{
		o.extra = vec2(r.x * 41.0, NOW * 0.15);
	}
	return true;
}

void main()
{
	int layer = int(LAYER + 0.5);
	uint n = uint(gl_InstanceID);
	vec4 r = random4(n * 2u + uint(layer) * 65537u);
	vec4 q = random4(n * 2u + 1u + uint(layer) * 65537u);
	Particle o;
	o.p = vec3_splat(0.0);
	o.a = vec3_splat(0.0);
	o.b = vec3_splat(0.0);
	o.right = vec3(AXIS_X.x, AXIS_Y.x, AXIS_Z.x);
	o.up = vec3(AXIS_X.y, AXIS_Y.y, AXIS_Z.y);
	o.color = vec3_splat(1.0);
	o.streak = vec3_splat(0.0);
	o.width = 0.0;
	o.alpha = 1.0;
	o.extra = vec2_splat(0.0);
	o.shape = SHAPE_DOT;
	o.lands = false;

	bool there;
	if (layer == LAYER_RAIN_SPLASH)
	{
		there = splash_at(o, n, q);
	}
	else if (layer == LAYER_DRIFT)
	{
		there = drift_at(o, r, q);
	}
	else if (layer == LAYER_LEAVES)
	{
		there = leaf_at(o, n);
	}
	else if (layer == LAYER_BURSTS)
	{
		there = burst_at(o, n);
	}
	else if (layer == LAYER_TREASURES)
	{
		there = treasure_at(o, n);
	}
	else
	{
		there = other_at(o, n, r, q);
	}
	if (there)
	{
		there = finished(o, r);
	}
	vec4 at = vec4(2.0, 2.0, 0.0, 1.0); // Outside of the picture
	if (there && o.alpha > 0.003)
	{
		at = to_clip(o.p + o.a * a_position.x + o.b * a_position.y);
	}
	gl_Position = at;
	v_part = vec4(a_position.xy, o.extra);
	v_part_color = vec4(o.color, saturate(o.alpha)); // Not multiplied by the alpha
	v_shape = vec4(o.shape, 0.0, 0.0, 0.0);
}
