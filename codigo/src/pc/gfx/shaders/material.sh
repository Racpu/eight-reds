// Surfaces made from photographs or HD images, with relief: the same as surface_source in gfx_metal.m.
#include "game.sh"
#include "noise.sh"
#include "puddles.sh"

SAMPLER2D(s_color0, 2);
SAMPLER2D(s_relief0, 3);
SAMPLER2D(s_color1, 4);
SAMPLER2D(s_relief1, 5);
SAMPLER2D(s_height0, 6); // The same images as s_relief0 and s_relief1. Read many times, so with a simpler filter.
SAMPLER2D(s_height1, 7);

uniform vec4 u_parts[4];    // Twice: tint, size; depth, mapping, round, gloss
uniform vec4 u_material[7]; // Repeat (2), mode, relief; wetness, time, metal, rust; cool, wrap (2); levels of color0, color1;
                            // puddles, mud, 1 if the pools are those of the castle; what they mirror; camera and sun in the world: x and z

#define MODE      u_material[0].z
#define RELIEF    u_material[0].w
#define WETNESS   u_material[1].x
#define TIME      u_material[1].y
#define METAL     u_material[1].z
#define RUST      u_material[1].w
#define COOL      u_material[2].x
#define WRAP      u_material[2].yz
#define LEVELS    u_material[3].xy
#define WORLD_UP  vec3(u_material[2].w, u_material[3].z, u_material[3].w)
#define PUDDLES   u_material[4].x
#define MUD       u_material[4].y
#define CHOSEN    u_material[4].z
#define RAW_PUDDLES u_material[4].w
#define SKY       u_material[5].rgb
#define SNOW_MAT  u_material[5].w
#define EYE       u_material[6].xy
#define TRUE_SUN  u_material[6].zw
#define MAPPING0  u_parts[1].y
#define ROUND0    u_parts[1].z
#define GLOSS0    u_parts[1].w

struct Layer
{
	vec3 color;
	vec3 slope; // How the height changes along the surface
	float height;
	float hollow;
	float shadow;
};
struct Surface
{
	vec3 color;
	vec3 shine;
};

float wrapped_one(float x, float kind, out float direction)
{
	direction = 1.0;
	if (kind > 1.5)
	{
		return clamp(x, 0.002, 0.998);
	}
	if (kind > 0.5)
	{
		float k = x - 2.0 * floor(x * 0.5);
		direction = k > 1.0 ? -1.0 : 1.0;
		return clamp(k > 1.0 ? 2.0 - k : k, 0.002, 0.998);
	}
	return x;
}
// Where to read a texture that is mirrored or ends. The direction is that of the slopes there.
vec2 wrapped(vec2 uv, vec2 kind, out vec2 direction)
{
	float x, y;
	vec2 at;
	at.x = wrapped_one(uv.x, kind.x, x);
	at.y = wrapped_one(uv.y, kind.y, y);
	direction = vec2(x, y);
	return at;
}

float height_at(sampler2D heights, vec2 uv, vec2 kind, vec2 uvdx, vec2 uvdy)
{
	vec2 direction;
	return texture2DGrad(heights, wrapped(uv, kind, direction), uvdx, uvdy).b;
}

// Moves uv to where the line of sight meets the relief, and returns how much light gets there.
// gu and gv are how much uv changes per world unit in each direction.
float find_relief(sampler2D heights, inout vec2 uv, vec3 gu, vec3 gv, vec3 dx, vec3 dy, vec3 n, vec3 view, vec3 sun, float depth, float strength, float near_by, vec2 kind)
{
	vec2 uvdx = vec2(dot(gu, dx), dot(gv, dx));
	vec2 uvdy = vec2(dot(gu, dy), dot(gv, dy));
	float world_depth = depth * strength / max(length(gu), 1e-6);
	float shadow = 1.0;

	BRANCH
	if (near_by > 0.0 && strength > 0.0)
	{
		// Without anisotropy the relief would be flat where it's seen from the side
		vec2 finer_x = uvdx * 0.6;
		vec2 finer_y = uvdy * 0.6;
		// Follow the line of sight down until it meets the relief
		float facing = max(dot(n, view), 0.4);
		vec3 along = view - n * dot(n, view);
		vec2 across = -vec2(dot(gu, along), dot(gv, along)) / facing * world_depth * near_by;
		int steps = int(mix(24.0, 8.0, facing) * (0.4 + 0.6 * near_by));
		float one_step = 1.0 / float(steps);
		float t = 0.0;
		float last = 0.0;
		float gap = 1.0;
		LOOP
		for (int i = 0; i <= steps; i++)
		{
			t = float(i) * one_step;
			gap = 1.0 - t - height_at(heights, uv + across * t, kind, finer_x, finer_y);
			if (gap <= 0.0)
			{
				break;
			}
			last = gap;
		}
		if (gap < 0.0 && t > 0.0)
		{
			// Closer to where the line really crosses
			float above = t - one_step;
			float below = t;
			t -= one_step * gap / (gap - last);
			LOOP
			for (int j = 0; j < 3; j++)
			{
				gap = 1.0 - t - height_at(heights, uv + across * t, kind, finer_x, finer_y);
				if (gap > 0.0)
				{
					above = t;
				}
				else
				{
					below = t;
				}
				t = 0.5 * (above + below);
			}
		}
		uv += across * min(t, 1.0);

		// And from there towards the sun, for the shadows of what sticks out
		float up = dot(n, sun);
		if (up > 0.0)
		{
			vec3 to_sun = sun - n * up;
			float start = height_at(heights, uv, kind, finer_x, finer_y);
			float covered = 0.0;
			vec2 path = vec2(dot(gu, to_sun), dot(gv, to_sun)) / max(up, 0.35) * world_depth * (1.0 - start);
			LOOP
			for (int m = 1; m <= 6; m++)
			{
				float k = float(m) / 6.0;
				covered = max(covered, (height_at(heights, uv + path * k, kind, finer_x, finer_y) - start - (1.0 - start) * k) * (1.3 - k));
			}
			shadow = 1.0 - 0.5 * near_by * smoothstep(0.02, 0.22, covered) * smoothstep(0.0, 0.2, up); // Not all at once when the sun moves
		}
	}
	return shadow;
}

// One projection of the photo
Layer sample_layer(sampler2D color, sampler2D relief, vec2 uv, vec3 gu, vec3 gv, vec3 dx, vec3 dy, float strength, float shadow, vec2 kind)
{
	Layer l;
	vec2 direction;
	vec2 uvdx = vec2(dot(gu, dx), dot(gv, dx));
	vec2 uvdy = vec2(dot(gu, dy), dot(gv, dy));
	l.shadow = shadow;
	vec2 at = wrapped(uv, kind, direction);
	vec4 r = texture2DGrad(relief, at, uvdx, uvdy);
	vec2 slopes = (r.xy * 2.0 - vec2_splat(1.0)) * direction;
	float up_z = sqrt(max(0.04, 1.0 - dot(slopes, slopes)));
	l.slope = -(slopes.x * normalize(gu) + slopes.y * normalize(gv)) / up_z * strength;
	l.height = r.b;
	l.hollow = mix(1.0, saturate((r.a - 0.2) / 0.8), min(strength, 1.0));
	l.color = texture2DGrad(color, at, uvdx, uvdy).rgb;
	return l;
}

Layer mixed_layers(Layer a, Layer b, float k)
{
	Layer l;
	l.color = mix(a.color, b.color, k);
	l.slope = mix(a.slope, b.slope, k);
	l.height = mix(a.height, b.height, k);
	l.hollow = mix(a.hollow, b.hollow, k);
	l.shadow = mix(a.shadow, b.shadow, k);
	return l;
}

Layer no_layer()
{
	Layer l;
	l.color = vec3_splat(0.0);
	l.slope = vec3_splat(0.0);
	l.height = 0.0;
	l.hollow = 0.0;
	l.shadow = 0.0;
	return l;
}

Layer sample_part(vec4 tint_size, vec4 look, float levels, sampler2D color, sampler2D relief, sampler2D heights, vec2 uv, vec2 uvdx, vec2 uvdy,
	vec3 p, vec3 dx, vec3 dy, vec3 n, vec3 view, vec3 sun, float strength, float near_by, float patches, vec2 kind)
{
	Layer sum = no_layer();
	float s = 1.0 / tint_size.w;
	bool natural = look.y > 1.5;
	bool as_original = look.y < 0.5;
	// What is the same for one projection and for three, as each time that a function is used makes the shader longer
	vec3 one_u = vec3(s, 0.0, 0.0);
	vec3 one_v = vec3(0.0, 0.0, s);
	vec2 one_uv = vec2_splat(0.0);
	float stretched = 0.0;
	vec3 weights = vec3(1.0, 0.0, 0.0);

	if (as_original)
	{
		// Like the original texture. The directions follow from how uv changes on the screen.
		vec2 repeat = u_material[0].xy;
		vec3 a = cross(dy, n);
		vec3 b = cross(n, dx);
		float det = dot(dx, a);
		det = abs(det) < 1e-9 ? 1e-9 : det;
		one_u = (a * uvdx.x + b * uvdy.x) / det * repeat.x + vec3_splat(1e-7);
		one_v = (a * uvdx.y + b * uvdy.y) / det * repeat.y + vec3_splat(1e-7);
		one_uv = uv * repeat;
		// In some places, such as beside doors, the original is stretched a lot or changes in one direction only. Just its colors
		// make sense there, with the relief laid over the surface.
		float sizes = dot(one_u, one_u) + dot(one_v, one_v);
		float across = length(cross(one_u, one_v));
		stretched = smoothstep(3.5, 6.0, (sizes + sqrt(max(sizes * sizes - 4.0 * across * across, 0.0))) / max(2.0 * across, 1e-12));
	}
	else if (natural)
	{
		// From three sides, so that slopes are not stretched
		weights = pow(abs(n), vec3_splat(5.0));
		weights /= weights.x + weights.y + weights.z;
		weights = max(weights - vec3_splat(0.06), vec3_splat(0.0));
		weights /= weights.x + weights.y + weights.z;
	}
	else
	{
		// Rows of stones are level on walls
		if (abs(n.y) < 0.75)
		{
			one_u = normalize(vec3(n.z, 0.0, -n.x)) * s;
			one_v = vec3(0.0, -s, 0.0);
		}
		one_uv = vec2(dot(p, one_u), dot(p, one_v));
	}

	LOOP
	for (int i = 0; i < 3; i++)
	{
		float weight = i == 0 ? weights.x : i == 1 ? weights.y : weights.z;
		BRANCH
		if (weight > 0.0)
		{
			vec3 gu = one_u;
			vec3 gv = one_v;
			vec2 at = one_uv;
			if (natural)
			{
				gu = i == 0 ? vec3(0.0, 0.0, s) : vec3(s, 0.0, 0.0);
				gv = i == 1 ? vec3(0.0, 0.0, s) : vec3(0.0, -s, 0.0);
				at = vec2(dot(p, gu), dot(p, gv));
			}
			float shadow = find_relief(heights, at, gu, gv, dx, dy, n, view, sun, look.x, strength * (1.0 - stretched), near_by * (1.0 - stretched), kind);
			Layer l = sample_layer(color, relief, at, gu, gv, dx, dy, strength * (1.0 - stretched), shadow, kind);
			BRANCH
			if (natural || stretched > 0.0)
			{
				vec3 gu2;
				vec3 gv2;
				vec2 at2;
				if (natural)
				{
					// Mixed with a larger and turned copy, so that the repetition doesn't show
					gu2 = (gu * 0.8 - gv * 0.6) * 0.37;
					gv2 = (gu * 0.6 + gv * 0.8) * 0.37;
					at2 = vec2(dot(p, gu2), dot(p, gv2)) + vec2_splat(0.37);
				}
				else
				{
					// Rounded, as it must not change from pixel to pixel
					float k = exp2(floor(log2(max(length(gu), length(gv))) + 0.5));
					gu2 = abs(n.y) < 0.98 ? normalize(vec3(n.z, 0.0, -n.x)) : vec3(1.0, 0.0, 0.0);
					gv2 = cross(gu2, n) * k;
					gu2 *= k;
					at2 = vec2(dot(p, gu2), dot(p, gv2));
				}
				Layer other = sample_layer(color, relief, at2, gu2, gv2, dx, dy, natural ? strength : strength * 0.7, 1.0, vec2_splat(0.0));
				if (natural)
				{
					float mixing = saturate(patches + (other.height - l.height) * 0.6);
					l.color = mix(l.color, other.color, mixing);
					l.slope = mix(l.slope, other.slope, mixing * 0.7);
					l.hollow = mix(l.hollow, other.hollow, mixing);
				}
				else
				{
					vec2 direction;
					other.color = texture2DLod(color, wrapped(at, kind, direction), max(levels - 4.0, 0.0)).rgb;
					l = mixed_layers(l, other, stretched);
				}
			}
			sum.color += l.color * weight;
			sum.slope += l.slope * weight;
			sum.height += l.height * weight;
			sum.hollow += l.hollow * weight;
			sum.shadow += l.shadow * weight;
		}
	}
	sum.color *= tint_size.rgb;
	return sum;
}

// Bends a normal towards that of the surface behind an edge
vec3 bent(vec3 r, vec3 n, vec3 neighbor, float edge, float width)
{
	if (dot(neighbor, neighbor) > 0.5)
	{
		float w = saturate(1.0 - edge / width);
		r = normalize(mix(r, normalize(n + neighbor), w * w));
	}
	return r;
}

// Makes sand look like quicksand: dark, wet and smooth, with folds that flow. The kinds are those of quicksand.h.
Layer sunk(int kind, Layer l, vec2 uv, vec2 uvdx, vec2 uvdy, vec3 p, vec3 dx, vec3 dy)
{
	float phase;
	float change;
	float deep = 1.0;
	if (kind == 2)
	{
		float r = length(p.xz);
		vec2 outwards = p.xz / max(r, 1.0);
		phase = r / 125.0 + TIME * 0.42 + 1.5 * noise3(p / 260.0);
		change = (abs(dot(dx.xz, outwards)) + abs(dot(dy.xz, outwards))) / 125.0;
		deep = smoothstep(0.0, 430.0, r);
	}
	else if (kind == 1)
	{
		phase = 2.6 * noise3(vec3(p.x / 420.0, TIME * 0.08, p.z / 420.0)) + 1.0 * noise3(vec3(p.x / 170.0, TIME * 0.14 + 40.0, p.z / 170.0));
		change = max(length(dx), length(dy)) / 150.0;
	}
	else
	{
		phase = uv.x * 6.0 + 1.5 * noise3(p / 260.0);
		change = (abs(uvdx.x) + abs(uvdy.x)) * 6.0;
	}
	// Rough lines, stronger in some places than in others, so that they look like sand and not like wood
	phase += 0.30 * noise3(p / 52.0) + 0.14 * noise3(p / 17.0);
	float seen = saturate(1.6 - change * 3.0) * smoothstep(0.15, 0.75, noise3(p / 330.0 + vec3_splat(21.0)));
	float wave = sin(phase * 6.2831853);
	float fold = 0.11 * wave + 0.05 * wave * abs(wave);
	if (kind == 4)
	{
		l.color *= 1.0 + 0.8 * fold * seen;
		return l;
	}
	l.color *= vec3(0.56, 0.51, 0.47) * mix(0.60, 1.0, deep) * (1.0 + fold * seen);
	l.slope *= 0.4;
	l.hollow = mix(l.hollow, 1.0, 0.6);
	l.shadow = mix(l.shadow, 1.0, 0.6);
	return l;
}

// Scratches, dents and rust. bare is how much of it is bare metal. The photo called metal is in the place of the second one.
Layer worn_metal(Layer l, vec3 p, vec3 n, vec3 dx, vec3 dy, out float bare)
{
	float k = METAL;
	if (COOL > 0.5)
	{
		k *= 1.0 - smoothstep(0.12, 0.30, (l.color.r - l.color.b) / max(max(max(l.color.r, l.color.g), l.color.b), 0.05));
	}
	vec3 a = abs(n);
	vec3 gu = a.x > max(a.y, a.z) ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
	vec3 gv = a.y > max(a.x, a.z) ? vec3(0.0, 0.0, 1.0) : vec3(0.0, -1.0, 0.0);
	float s = 1.0 / 260.0;
	vec2 at = vec2(dot(p, gu), dot(p, gv)) * s;
	vec2 atdx = vec2(dot(dx, gu), dot(dx, gv)) * s;
	vec2 atdy = vec2(dot(dy, gu), dot(dy, gv)) * s;
	vec3 w = texture2DGrad(s_color1, at, atdx, atdy).rgb;
	vec2 d = texture2DGrad(s_relief1, at, atdx, atdy).xy * 2.0 - vec2_splat(1.0);
	// Rust begins where water stays: in hollows and at the bottom of stains
	float edge = 1.10 - 0.55 * RUST;
	float rust = saturate(k * 1.5) * smoothstep(edge - 0.12, edge + 0.16, w.g + 0.16 * (1.0 - l.hollow) + 0.08 * w.b);
	l.color *= mix(1.0, 0.62 + 0.76 * w.r, k);
	l.slope -= (d.x * gu + d.y * gv) * 0.6 * k * min(RELIEF, 1.0);
	// As dark as the metal it covers
	l.color = mix(l.color, mix(vec3(0.30, 0.15, 0.08), vec3(0.62, 0.36, 0.19), w.r) * (0.45 + 0.9 * dot(l.color, vec3(0.3, 0.59, 0.11))), 0.72 * rust);
	bare = k * (1.0 - 0.85 * rust);
	return l;
}

// How much brighter each color is behind an edge. Must match pack_seam in smooth_edges.c.
vec3 seam_ratio(float seam)
{
	float s = floor(seam + 0.5);
	vec3 parts = vec3(mod(floor(s / 16384.0), 128.0), mod(floor(s / 128.0), 128.0), mod(s, 128.0));
	return exp2((parts / 127.0 - vec3_splat(0.5)) * 4.0);
}
// Narrow strips end before the change does, and what comes after them doesn't know about it
float seam_depth(float seam)
{
	float i = mod(floor(floor(seam + 0.5) / 2097152.0), 8.0);
	return i < 0.5 ? 3.0 : i < 1.5 ? 6.0 : i < 2.5 ? 12.0 : i < 3.5 ? 20.0 : i < 4.5 ? 28.0 : i < 5.5 ? 40.0 : i < 6.5 ? 56.0 : 1000.0;
}

// Where two materials meet there would be a straight line. Both sides take on the color in between, up to an uneven distance, and
// end in the same crumbs of stone and earth. All of that follows from the place alone, so it goes on across the edge.
Layer hidden_seams(Layer l, vec3 average, vec4 edges, vec4 seams, vec3 p, float seen, float width, out float most)
{
	vec3 grey = vec3(0.30, 0.59, 0.11);
	float crumbs = 0.0;
	float uneven = noise3(p / 38.0);
	float small = noise3(p / 9.0 + vec3_splat(31.0));
	vec3 own = max(average, vec3_splat(0.02));
	vec3 between = own;
	bool grass = own.g > 1.15 * max(own.r, own.b);
	most = 0.0;
	UNROLL
	for (int i = 0; i < 4; i++)
	{
		float seam = i == 0 ? seams.x : i == 1 ? seams.y : i == 2 ? seams.z : seams.w;
		float edge = i == 0 ? edges.x : i == 1 ? edges.y : i == 2 ? edges.z : edges.w;
		if (seam > 0.0)
		{
			vec3 other = own * seam_ratio(seam);
			vec3 middle = 0.5 * (own + other);
			// Between green and grey there is no bright green, but earth and moss
			float differs = smoothstep(0.05, 0.26, length(own / (own.r + own.g + own.b) - other / (other.r + other.g + other.b)));
			middle = mix(middle, dot(middle, grey) * vec3(1.12, 1.0, 0.74), 0.55 * differs) * (1.0 - 0.45 * differs);
			float away = edge + (l.height - 0.5) * 9.0;
			float most_wide = seam_depth(seam);
			float w = 1.0 - smoothstep(0.0, min(width * mix(0.45 + 1.1 * uneven, 0.10 + 0.55 * uneven * uneven + 0.25 * small, differs), max(most_wide - 4.5, 1.0)), away);
			between = mix(between, middle, w);
			most = max(most, w);
			float end = min(2.5 + 15.0 * uneven * uneven + 4.0 * small, 0.7 * most_wide);
			crumbs = max(crumbs, (1.0 - smoothstep(0.35 * end, end, away)) * (grass ? differs : 1.0));
		}
	}
	if (most > 0.0)
	{
		// With the details of this side
		vec3 mixed = between * clamp(dot(l.color, grey) / dot(own, grey), 0.0, 2.5);
		l.color = mix(l.color, mixed, smoothstep(0.0, 0.35, most));
		crumbs *= saturate(2.0 - seen / 4.0);
		if (crumbs > 0.0)
		{
			vec3 q = p / 6.5;
			float at = noise3(q);
			float fine = noise3(p / 2.3 + vec3_splat(5.0));
			float rough = 0.62 * at + 0.38 * mix(0.5, fine, saturate(2.0 - seen / 1.2));
			vec3 bumps = vec3(noise3(q + vec3(0.15, 0.0, 0.0)), noise3(q + vec3(0.0, 0.15, 0.0)), noise3(q + vec3(0.0, 0.0, 0.15))) - vec3_splat(at);
			l.color = mix(l.color, between * (0.62 + 0.70 * rough), 0.88 * crumbs);
			l.slope = mix(l.slope, -bumps * 3.2, 0.85 * crumbs);
			l.hollow = mix(l.hollow, 0.62 + 0.5 * rough, crumbs);
			l.shadow = mix(l.shadow, 1.0, 0.8 * crumbs);
		}
	}
	return l;
}

// Some parts of levels aren't where their vertices say. Where they are and how they are turned follows from how they see
// the camera and the sun, like in draw_grass.
vec2 in_world(vec3 p, vec3 camera, vec3 sun)
{
	vec2 turn = vec2(dot(TRUE_SUN, sun.xz), TRUE_SUN.x * sun.z - TRUE_SUN.y * sun.x);
	float size = length(turn);
	if (size < 0.0001 || (turn.x > 0.0 && abs(turn.y) < 0.002 * size))
	{
		turn = vec2(1.0, 0.0);
	}
	else
	{
		turn /= size;
	}
	vec2 d = p.xz - camera.xz;
	return vec2(turn.x * d.x + turn.y * d.y, turn.x * d.y - turn.y * d.x) + EYE;
}

float near_seam(float near_by, float seam, float edge)
{
	return seam > 0.0 ? near_by * smoothstep(0.0, min(46.0, seam_depth(seam)), edge) : near_by;
}

// Lit is the normal that the original light is made with
Surface surface_of(vec4 original, vec2 uv, vec2 uvdx, vec2 uvdy, vec3 p, vec3 dx, vec3 dy, bool bars, vec3 n, vec3 rounded, vec3 lit, vec4 edges, vec4 seams, float boundary_mask, vec3 camera, vec3 sun)
{
	bool natural = MAPPING0 > 1.5;
	int quicksand = int(length(n) + 0.5) - 1;
	n = normalize(n);

	vec3 view = camera - p;
	float away = length(view);
	view /= max(away, 0.001);
	if (dot(n, view) < 0.0)
	{
		n = -n;
		rounded = -rounded;
		lit = -lit;
	}
	// Walls are seen from further away than the ground
	float near_by = saturate(1.6 - away / mix(3000.0, 1800.0, abs(n.y)));
	if (bars || MODE > 3.5)
	{
		near_by = 0.0; // Would not fit the shape that is cut out
	}
	if (quicksand > 0 && quicksand < 4)
	{
		near_by *= 0.3;
	}
	// Most of the ground is far from any edge
	float seam_width = natural ? 62.0 : 34.0;
	float reach = seam_width * 1.55 + 5.0;
	bool joins = MODE < 2.5 && ((seams.x > 0.0 && edges.x < reach) || (seams.y > 0.0 && edges.y < reach) || (seams.z > 0.0 && edges.z < reach) || (seams.w > 0.0 && edges.w < reach));
	if (joins)
	{
		// The relief would be cut off along a line
		near_by = near_seam(near_by, seams.x, edges.x);
		near_by = near_seam(near_by, seams.y, edges.y);
		near_by = near_seam(near_by, seams.z, edges.z);
		near_by = near_seam(near_by, seams.w, edges.w);
	}
	float large = noise3(p / 1100.0);
	float small = noise3(p / 310.0 + vec3_splat(7.0));
	float patches = 0.2 + 0.45 * smoothstep(0.3, 0.7, small) + 0.2 * saturate(away / 6000.0);

	bool two = MODE > 1.5 && MODE < 2.5;
	float green = two ? (original.g - original.r * 1.15) * 7.0 + 0.5 : 2.0;
	Layer l = no_layer();
	BRANCH
	if (green > -0.6)
	{
		l = sample_part(u_parts[0], u_parts[1], LEVELS.x, s_color0, s_relief0, s_height0, uv, uvdx, uvdy, p, dx, dy, n, view, sun, RELIEF, near_by, patches, WRAP);
	}
	BRANCH
	if (green < 1.6)
	{
		Layer other = sample_part(u_parts[2], u_parts[3], LEVELS.y, s_color1, s_relief1, s_height1, uv, uvdx, uvdy, p, dx, dy, n, view, sun, RELIEF, near_by, patches, vec2_splat(0.0));
		// The relief decides where the grass ends
		float k = green > -0.6 ? smoothstep(0.35, 0.65, green + (l.height - other.height) * 0.9) : 0.0;
		l = mixed_layers(other, l, k);
	}

	float metal = 0.0;
	if (METAL > 0.0)
	{
		l = worn_metal(l, p, n, dx, dy, metal);
	}
	if (quicksand > 0)
	{
		l = sunk(quicksand, l, uv, uvdx, uvdy, p, dx, dy);
	}
	if (joins)
	{
		float most;
		vec3 average = green < 0.5 ? texture2DLod(s_color1, vec2_splat(0.5), LEVELS.y - 2.0).rgb * u_parts[2].rgb : texture2DLod(s_color0, vec2_splat(0.5), LEVELS.x - 2.0).rgb * u_parts[0].rgb;
		l = hidden_seams(l, average, edges, seams, p, max(length(dx), length(dy)), seam_width, most);
		lit = normalize(mix(lit, rounded, most)); // The change of color contains that of the light already
	}

	float pool = 0.0;
	float pool_depth = 0.0;
	float mud = 0.0;
	float stream = 0.0;
	float wall_stream = 0.0;
	vec2 on_map = vec2_splat(0.0);
	vec3 world_up = dot(WORLD_UP, WORLD_UP) > 0.5 ? normalize(WORLD_UP) : vec3(0.0, 1.0, 0.0);
	float level_up = dot(n, world_up); // True world flatness, including tilting bridges and moving platforms
	vec3 base_col = (MODE > 0.5 && MODE < 1.5) ? l.color * original.rgb : l.color;
	float grass_tint = smoothstep(0.03, 0.14, base_col.g - max(base_col.r, base_col.b) * 0.94);
	float porous = two ? max(smoothstep(0.15, 0.65, green), grass_tint * 0.80) : grass_tint * 0.80;
	BRANCH
	if ((PUDDLES > 0.0 || MUD > 0.0) && level_up > 0.93)
	{
		on_map = in_world(p, camera, sun);
		float hollow = hollows(on_map, CHOSEN);
		float blur = 0.0022 * max(length(dx), length(dy));
		// Organic setback from walls, cliffs, ledges and slope transitions so puddles never end in a straight polygon line
		float shore_wobble = 0.55 * noise3(p / 46.0 + vec3_splat(13.0)) + 0.30 * noise3(p / 19.0 + vec3_splat(29.0)) + 0.15 * (1.0 - l.height);
		float boundary_drop = 0.0;
		float bmask = floor(boundary_mask + 0.5);
		if (bmask > 0.5)
		{
			float reach_w = 16.0 + 36.0 * shore_wobble;
			UNROLL
			for (int i = 0; i < 4; i++)
			{
				float bit = mod(floor(bmask / exp2(float(i))), 2.0);
				float d = i == 0 ? edges.x : i == 1 ? edges.y : i == 2 ? edges.z : edges.w;
				if (bit > 0.5)
				{
					float prox = 1.0 - smoothstep(0.0, reach_w, d);
					boundary_drop = max(boundary_drop, prox * prox * 0.48);
				}
			}
		}
		float smooth_up = dot(rounded, world_up);
		float slope_drop = smooth_up < 0.972 ? smoothstep(0.972, 0.948, smooth_up) * (0.36 + 0.16 * shore_wobble) : 0.0;
		float edge_pull = max(boundary_drop, slope_drop);
		// Water collects in stone/brick crevices and ground hollows first, leaving raised stones dry
		float edge = 1.06 - 0.40 * PUDDLES;
		float basin = hollow - (l.height - 0.5) * 0.065 - edge_pull;
		pool = pool_at(basin, smooth_up, PUDDLES, blur);
		pool_depth = saturate((basin - edge) / 0.14);
		mud = mud_at(hollow + (l.height - 0.5) * 0.05, level_up, MUD, blur) * (two ? saturate(green + 0.6) * 0.4 + 0.6 : 1.0);
		l.color *= 1.0 - 0.26 * smoothstep(edge - 0.09, edge, hollow - (l.height - 0.5) * 0.04 - edge_pull) * smoothstep(0.948, 0.972, smooth_up) * smoothstep(0.0, 0.15, PUDDLES);
		BRANCH
		if (mud > 0.0)
		{
			// Lumps, with more water in between while it's fresh
			vec2 q = on_map / 21.0;
			float at = noise3(vec3(q.x, 5.0, q.y)) + 0.45 * noise3(vec3(q.x * 2.7, 8.0, q.y * 2.7));
			float at_x = noise3(vec3(q.x + 0.12, 5.0, q.y)) + 0.45 * noise3(vec3(q.x * 2.7 + 0.32, 8.0, q.y * 2.7));
			float at_z = noise3(vec3(q.x, 5.0, q.y + 0.12)) + 0.45 * noise3(vec3(q.x * 2.7, 8.0, q.y * 2.7 + 0.32));
			vec3 bumps = vec3(at_x - at, 0.0, at_z - at) * 2.1 * saturate(1.4 - away / 2600.0);
			float bright = dot(l.color, vec3(0.3, 0.59, 0.11));
			vec3 earth = mix(vec3(0.23, 0.145, 0.075), vec3(0.40, 0.275, 0.165), saturate(at * 0.55 + 0.25 * large)) * (0.80 + 0.55 * bright);
			earth *= mix(1.22, 0.92, saturate(MUD * 1.3)); // Lighter when it dries
			l.color = mix(l.color, earth, 0.95 * mud);
			l.slope = mix(l.slope, bumps, 0.85 * mud);
			l.hollow = mix(l.hollow, 0.55 + 0.35 * at, mud);
			l.shadow = mix(l.shadow, 1.0, mud);
		}
		l.color *= 1.0 - 0.34 * pool;
		l.slope *= 1.0 - 0.9 * pool;
		l.shadow = mix(l.shadow, 1.0, 0.7 * pool);
	}
	// On tilted wet surfaces, ramps and tilting bridges, thin transparent rivulets follow real relief crevices downhill.
	// Uses constant animation speeds and smooth zero-fade near horizontal so moving seesaw bridges never jump or reverse flow.
	float tilt = sqrt(max(0.0, 1.0 - level_up * level_up));
	float slope_mask = smoothstep(0.08, 0.30, tilt) * smoothstep(0.28, 0.58, level_up);
	BRANCH
	if (slope_mask > 0.005 && (RAW_PUDDLES > 0.0 || WETNESS > 0.0) && away < 2200.0)
	{
		vec2 slope_map = in_world(p, camera, sun);
		float s_hollow = hollows(slope_map, CHOSEN);
		float s_edge = 1.06 - 0.40 * RAW_PUDDLES;
		float near_s_pool = PUDDLES > 0.0 ? smoothstep(s_edge - 0.14, s_edge + 0.02, s_hollow) * RAW_PUDDLES : 0.0;
		float residual = PUDDLES > 0.0 ? RAW_PUDDLES * 0.35 : RAW_PUDDLES * 0.18;
		float slope_amt = max(WETNESS * 0.85, max(near_s_pool, residual)) * slope_mask;
		vec3 down_raw = n * level_up - world_up;
		float down_len = length(down_raw);
		if (slope_amt > 0.005 && down_len > 0.005)
		{
			vec3 downhill = down_raw / down_len;
			vec3 across = normalize(cross(n, downhill));
			float u_s = dot(p, across);
			float v_s = dot(p, downhill);
			// Fixed micro-channels follow the surface's real relief valleys; water droplets glide steadily downhill inside them
			float weave = 0.42 * noise3(vec3(u_s / 36.0, v_s / 95.0, 3.0)) + (0.5 - l.height) * 0.85;
			float ch1 = noise3(vec3(u_s / 13.0 + weave, v_s / 150.0, 17.0));
			float ch2 = noise3(vec3(u_s / 7.5 - weave * 0.5, v_s / 88.0, 41.0));
			float channel = smoothstep(0.62, 0.85, ch1 * 0.58 + ch2 * 0.42 + (0.45 - l.height) * 0.22);
			float pulse1 = noise3(vec3(u_s / 11.0 + weave, v_s / 36.0 - TIME * 1.35, 61.0));
			float pulse2 = noise3(vec3(u_s / 6.5 + weave * 0.65, v_s / 22.0 - TIME * 2.15, 83.0));
			float pulse_ahead = noise3(vec3(u_s / 11.0 + weave, (v_s + 4.0) / 36.0 - TIME * 1.35, 61.0));
			float bead = smoothstep(0.50, 0.84, pulse1 * 0.60 + pulse2 * 0.40);
			// On bridges/planks (where standing puddles are off), water breaks at deep plank gaps instead of painting across them
			float seam_break = PUDDLES <= 0.0 ? smoothstep(0.14, 0.30, l.height) : 1.0;
			stream = channel * (0.35 + 0.65 * bead) * slope_amt * seam_break * (1.0 - 0.80 * porous) * saturate(1.4 - away / 2000.0) * (1.0 - pool);
			l.color *= 1.0 - 0.14 * stream;
			l.slope = mix(l.slope, l.slope * 0.72 + downhill * ((pulse_ahead - pulse1) * 0.65), 0.50 * stream);
			l.shadow = mix(l.shadow, 1.0, 0.20 * stream);
		}
	}
	// On exterior vertical walls near a puddle (or in rain), narrow translucent rivulets and beads trickle down mortar/cracks
	float wall_mask = smoothstep(-0.14, 0.08, level_up) * smoothstep(0.52, 0.22, level_up);
	BRANCH
	if (wall_mask > 0.005 && (RAW_PUDDLES > 0.0 || WETNESS > 0.0) && away < 2100.0)
	{
		vec2 wall_map = in_world(p, camera, sun);
		vec2 wall_out = n.xz / max(length(n.xz), 1e-4);
		float wall_hollow = max(hollows(wall_map, CHOSEN), max(hollows(wall_map - wall_out * 36.0, CHOSEN), hollows(wall_map - wall_out * 72.0, CHOSEN)));
		float wall_edge = 1.06 - 0.40 * RAW_PUDDLES;
		float near_pool = RAW_PUDDLES > 0.0 ? smoothstep(wall_edge - 0.10, wall_edge + 0.02, wall_hollow) * saturate(RAW_PUDDLES * 1.40) : 0.0;
		float wall_wet = max(near_pool, WETNESS * 0.42) * wall_mask * (1.0 - 0.78 * porous) * saturate(1.4 - away / 1900.0);
		if (wall_wet > 0.005)
		{
			vec3 down_raw = n * level_up - world_up;
			float down_len = length(down_raw);
			if (down_len > 0.005)
			{
				vec3 downhill = down_raw / down_len;
				vec3 across = normalize(cross(n, downhill));
				float u_w = dot(p, across);
				float v_w = dot(p, downhill);
				// Fixed damp tracks weave along stone/brick seams while droplets slide downward inside them
				float weave = 0.50 * noise3(vec3(u_w / 28.0, v_w / 85.0, 9.0)) + (0.5 - l.height) * 0.85;
				float track = noise3(vec3(u_w / 12.0 + weave, v_w / 240.0, 29.0));
				float fine_track = noise3(vec3(u_w / 6.5 - weave * 0.5, v_w / 150.0, 53.0));
				float bead = noise3(vec3(u_w / 9.5 + weave * 0.8, v_w / 34.0 - TIME * 2.6, 71.0));
				float bead_ahead = noise3(vec3(u_w / 9.5 + weave * 0.8, (v_w + 4.0) / 34.0 - TIME * 2.6, 71.0));
				float rivulet = smoothstep(0.64, 0.85, track * 0.60 + fine_track * 0.40 + (0.45 - l.height) * 0.22);
				float drop_pulse = smoothstep(0.55, 0.88, bead);
				wall_stream = rivulet * (0.36 + 0.64 * drop_pulse) * wall_wet;
				l.color *= 1.0 - 0.16 * wall_stream;
				l.slope = mix(l.slope, l.slope * 0.72 + downhill * ((bead_ahead - bead) * 0.85), 0.52 * wall_stream);
				l.shadow = mix(l.shadow, 1.0, 0.20 * wall_stream);
			}
		}
	}

	Surface made;
	made.color = l.color;
	if (MODE > 0.5 && MODE < 1.5)
	{
		made.color *= mix(original.rgb, vec3_splat(dot(original.rgb, vec3(0.3, 0.59, 0.11))), mud);
	}
	// Images already have the right light and dark places
	made.color *= MODE > 2.5 ? 1.0 : natural ? 0.82 + 0.24 * large + 0.12 * small : 0.9 + 0.13 * large + 0.07 * small;

	// The levels have their own light, so only the difference that the relief makes is added
	vec3 slope = l.slope - rounded * dot(l.slope, rounded);
	vec3 bumped = normalize(rounded - slope);
	float flat_light = 0.5 + 0.5 * dot(lit, sun);
	float light = 0.5 + 0.5 * dot(bumped, sun);
	float relative = clamp((0.12 + light * light) / (0.12 + flat_light * flat_light), 0.35, 1.5);
	made.color *= relative * mix(0.45, 1.06, l.hollow) * l.shadow;

	// Hemisphere indirect lighting: cool sky-dome fill from above and warm ground bounce from below
	{
		float hemi = 0.5 + 0.5 * dot(bumped, world_up);
		float shadow_side = 1.0 - saturate(dot(bumped, sun));
		float sky_max = max(SKY.r, max(SKY.g, SKY.b));
		vec3 sky_norm = sky_max > 0.05 ? (SKY / max(sky_max, 0.15)) : vec3(0.84, 0.92, 1.04);
		vec3 sky_bounce = mix(vec3(0.84, 0.92, 1.06), sky_norm * 1.04, 0.55);
		vec3 ground_bounce = mix(vec3(1.04, 0.96, 0.82), vec3(0.92, 1.02, 0.80), smoothstep(0.02, 0.25, made.color.g - made.color.r));
		vec3 hemi_tint = mix(ground_bounce, sky_bounce, hemi);
		float under_bounce = (1.0 - hemi) * (1.0 - hemi) * 0.10;
		made.color = made.color * mix(vec3_splat(1.0), hemi_tint, 0.22 + 0.18 * shadow_side) + made.color * ground_bounce * under_bounce;
	}

	made.shine = vec3_splat(0.0);
	vec3 halfway = normalize(view + sun);
	float facing = saturate(dot(bumped, halfway));
	float glancing = pow(1.0 - saturate(dot(bumped, view)), 4.0);
	if (metal > 0.0)
	{
		// Dark ground, a bright horizon and the sky, as blurred as rough metal shows them
		vec3 mirrored = reflect(-view, bumped);
		float up = mirrored.y + 0.30 * (noise3(mirrored * 2.6 + p / 700.0) - 0.5);
		float around = 0.26 + 0.34 * smoothstep(-0.7, -0.08, up) + 0.62 * smoothstep(-0.10, 0.14, up) - 0.34 * smoothstep(0.25, 0.95, up);
		vec3 own = made.color / max(max(max(made.color.r, made.color.g), made.color.b), 0.1);
		made.color *= mix(1.0, 0.42 + 0.95 * around, metal);
		made.shine = metal * l.hollow * (0.42 * pow(facing, 70.0) + 0.12 * pow(facing, 12.0) + 0.20 * glancing * around) * mix(vec3_splat(1.0), own, 0.55);
	}
	if (GLOSS0 > 0.0)
	{
		vec3 g_refl = reflect(-view, bumped);
		float hall_band = 0.62 + 0.38 * smoothstep(-0.1, 0.75, g_refl.y);
		made.shine = GLOSS0 * l.hollow * (0.58 * pow(facing, 56.0) + 0.36 * glancing * hall_band) * mix(vec3(1.0, 0.98, 0.93), SKY, 0.32);
	}
	// Realistic alpine snow shading: wind-carved sastrugi drifts, glacial-blue subsurface scattering,
	// velvety powder rim glow, crisp view-dependent diamond ice sparkles, and natural snow dusting on winter ledges!
	BRANCH
	if (SNOW_MAT > 0.01 && WETNESS < 0.1 && mud < 0.1)
	{
		float snow_str = saturate(SNOW_MAT);
		float flat_snow = smoothstep(0.28, 0.78, level_up);
		// Wind-sculpted snowdrift ripples (sastrugi) gently modulating snow slopes & crests
		vec2 drift_uv = vec2(p.x * 0.0085 + p.z * 0.0032, p.z * 0.022 - p.x * 0.0085);
		float drift_w = noise3(vec3(drift_uv, 4.0)) * 0.62 + noise3(vec3(drift_uv * 2.4 + vec2(3.1, 7.4), 11.0)) * 0.38;
		float drift_dx = noise3(vec3(drift_uv + vec2(0.08, 0.0), 4.0)) - noise3(vec3(drift_uv - vec2(0.08, 0.0), 4.0));
		float drift_dz = noise3(vec3(drift_uv + vec2(0.0, 0.08), 4.0)) - noise3(vec3(drift_uv - vec2(0.0, 0.08), 4.0));
		vec3 snow_n = normalize(bumped + vec3(drift_dx, 0.0, drift_dz) * (0.55 * flat_snow));

		float snow_sun = saturate(dot(snow_n, sun));
		float snow_view = saturate(dot(snow_n, view));
		float snow_half = saturate(dot(snow_n, halfway));

		// Pure crisp alpine white in sunlight + cool glacial azure subsurface scattering in crevices & shade
		float lum = dot(made.color, vec3(0.30, 0.59, 0.11));
		float powder_val = clamp(0.76 + 0.24 * lum + 0.08 * (drift_w - 0.5), 0.70, 1.04);
		vec3 sunlit_snow = vec3(0.96, 0.985, 1.03) * powder_val;
		vec3 sss_blue = vec3(0.66, 0.82, 1.02) * (0.82 + 0.22 * lum);
		float sss_amt = saturate((1.0 - snow_sun) * 0.62 + (1.0 - l.hollow) * 0.42 + (0.55 - drift_w) * 0.22);
		vec3 alpine = mix(sunlit_snow, sss_blue, sss_amt * 0.65);
		// Soft powdery velvet grazing rim (real snow back/forward scatters softly along crests)
		float velvet = pow(1.0 - snow_view, 2.4) * (0.28 + 0.72 * snow_sun);
		alpine = mix(alpine, vec3(0.98, 0.995, 1.04), velvet * 0.32);
		made.color = mix(made.color, alpine, (0.62 + 0.24 * flat_snow) * snow_str);

		// View-dependent sunlit diamond micro-sparkles (quantized 3D ice crystal facets!)
		float near_glint = saturate(1.7 - away / 1550.0);
		vec3 cell1 = floor(p * 0.42);
		vec3 cell2 = floor(p * 0.88 + vec3_splat(37.0));
		float h1a = hash1(cell1);
		float h1b = hash1(cell1 + vec3(19.3, 47.1, 11.7));
		float h1c = hash1(cell1 + vec3(71.9, 13.4, 53.2));
		vec3 facet1 = normalize(snow_n + (vec3(h1a, h1b, h1c) - vec3_splat(0.5)) * 1.45);
		float g1 = pow(saturate(dot(facet1, halfway)), 92.0) * smoothstep(0.68, 0.94, hash1(cell1 + vec3_splat(91.0)));

		float h2a = hash1(cell2);
		float h2b = hash1(cell2 + vec3(31.7, 17.2, 61.9));
		float h2c = hash1(cell2 + vec3(5.3, 83.1, 29.4));
		vec3 facet2 = normalize(snow_n + (vec3(h2a, h2b, h2c) - vec3_splat(0.5)) * 1.55);
		float g2 = pow(saturate(dot(facet2, halfway)), 110.0) * smoothstep(0.62, 0.92, hash1(cell2 + vec3_splat(43.0)));

		float glint = saturate(g1 * 1.35 + g2 * 1.10) * near_glint * (0.28 + 0.72 * snow_sun);
		float soft_sheen = (0.14 * pow(snow_half, 28.0) + 0.16 * pow(1.0 - snow_view, 3.2)) * (0.4 + 0.6 * snow_sun);
		vec3 crystal_col = mix(vec3(0.84, 0.95, 1.0), vec3(1.0, 1.0, 1.0), smoothstep(0.2, 0.8, glint));
		made.shine += (soft_sheen * vec3(0.86, 0.94, 1.0) + glint * 1.15 * crystal_col) * snow_str;
	}
	else if (SNOW_MAT < -0.01 && WETNESS < 0.1 && mud < 0.1)
	{
		// Natural fresh snow dusting settling onto upward-facing rock cliff shelves, roofs & fences in snow levels
		float winter = saturate(-SNOW_MAT);
		float ledge_noise = noise3(p / 95.0) * 0.55 + noise3(p / 32.0 + vec3_splat(13.0)) * 0.45;
		float dust_mask = smoothstep(0.54, 0.84, level_up + (l.height - 0.5) * 0.24 + (ledge_noise - 0.5) * 0.28) * winter;
		if (dust_mask > 0.01)
		{
			float s_sun = saturate(dot(bumped, sun));
			vec3 frost = mix(vec3(0.76, 0.86, 0.98), vec3(0.95, 0.98, 1.02), 0.35 + 0.65 * s_sun);
			made.color = mix(made.color, frost, dust_mask * 0.72);
			made.shine += dust_mask * 0.12 * pow(1.0 - saturate(dot(bumped, view)), 3.0) * vec3(0.88, 0.95, 1.0);
		}
	}
	if (WETNESS > 0.0)
	{
		// Rain makes hard surfaces subtly glossy and porous grass/moss gently darker without looking like plastic
		float wet = WETNESS * smoothstep(0.2, 0.8, level_up);
		float wet_gloss = 1.0 - 0.68 * porous;
		made.color *= 1.0 - 0.14 * wet;
		made.shine += wet * wet_gloss * (0.28 * pow(facing, 55.0) + 0.16 * glancing * (1.0 - 0.65 * l.height)) * vec3(0.86, 0.92, 1.0);
	}
	if (stream > 0.0)
	{
		float fresnel = pow(1.0 - saturate(dot(bumped, view)), 3.0);
		float stream_mirror = (0.06 + 0.24 * fresnel) * stream;
		made.color *= 1.0 - 0.18 * stream_mirror;
		made.shine += SKY * stream_mirror * 0.42 + stream * (0.45 * pow(facing, 120.0) + 0.10 * fresnel) * vec3(0.92, 0.96, 1.0);
	}
	if (wall_stream > 0.0)
	{
		float fresnel = pow(1.0 - saturate(dot(bumped, view)), 3.0);
		float wall_mirror = (0.06 + 0.24 * fresnel) * wall_stream;
		made.color *= 1.0 - 0.18 * wall_mirror;
		made.shine += SKY * wall_mirror * 0.40 + wall_stream * (0.50 * pow(facing, 130.0) + 0.11 * fresnel) * vec3(0.92, 0.96, 1.0);
	}
	if (mud > 0.0)
	{
		made.shine += mud * saturate(MUD * 1.6 - 0.3) * (0.20 * pow(facing, 34.0) + 0.16 * pow(1.0 - saturate(dot(bumped, view)), 3.0)) * SKY;
	}
	BRANCH
	if (pool > 0.0)
	{
		// Realistic translucent puddle water with depth clarity, raindrop impacts, and live expanding Mario ripples
		vec2 tilt = 0.012 * (vec2(noise3(vec3(on_map / 34.0, TIME * 0.7)), noise3(vec3(on_map.yx / 34.0, TIME * 0.7 + 9.0))) - vec2_splat(0.5));
		if (WETNESS > 0.0)
		{
			tilt += drops(on_map, TIME) * WETNESS * saturate(1.5 - away / 1500.0);
		}
		float ripple_foam = 0.0;
		tilt += player_ripples(on_map, ripple_foam) * saturate(1.6 - away / 1800.0);
		vec3 water = normalize(vec3(-tilt.x, 1.0, -tilt.y));
		vec3 up = reflect(-view, water);
		float fresnel = pow(1.0 - saturate(dot(water, view)), 2.1);
		float mirrored = (0.18 + 0.14 * pool_depth) + (0.68 - 0.06 * pool_depth) * fresnel;
		vec2 above = up.xz / max(up.y, 0.12);
		float cloud_tex = 0.72 + 0.52 * noise3(vec3(above * 1.7, TIME * 0.03));
		vec3 sky = SKY * mix(1.78, 0.96, smoothstep(0.0, 0.65, up.y)) * cloud_tex;
		float glint = (pow(saturate(dot(water, halfway)), 220.0) + 0.14 * pow(saturate(dot(water, halfway)), 28.0)) * (1.0 - 0.65 * WETNESS);
		vec3 absorption = mix(vec3(0.93, 0.96, 0.98), vec3(0.68, 0.78, 0.84), pool_depth);
		made.color *= mix(vec3_splat(1.0), absorption * (1.0 - mirrored), pool);
		vec3 foam_col = mix(SKY, vec3_splat(1.0), 0.55) * (0.48 * ripple_foam);
		made.shine = mix(made.shine, sky * mirrored + vec3_splat(glint) + foam_col, pool);
	}
	return made;
}

// flat0 to flat6 are the normal, the camera, the sun, the normals of four neighbors and the seams, one after the other
Surface surface_at(vec4 original, vec2 uv, vec4 place, vec3 smooth_normal, vec4 edges, vec4 flat0, vec4 flat1, vec4 flat2, vec4 flat3, vec4 flat4, vec4 flat5, vec4 flat6)
{
	vec3 p = place.xyz;
	vec3 n = normalize(flat0.xyz);
	vec3 camera = vec3(flat0.w, flat1.xy);
	vec3 sun = vec3(flat1.zw, flat2.x);
	vec3 smoothed = dot(smooth_normal, smooth_normal) > 0.01 ? normalize(smooth_normal) : n;
	float width = ROUND0 > 0.0 ? ROUND0 : MAPPING0 > 1.5 ? 34.0 : 13.0;
	vec3 rounded = bent(smoothed, n, flat2.yzw, edges.x, width);
	rounded = bent(rounded, n, flat3.xyz, edges.y, width);
	rounded = bent(rounded, n, vec3(flat3.w, flat4.xy), edges.z, width);
	rounded = bent(rounded, n, vec3(flat4.zw, flat5.x), edges.w, width);
	return surface_of(original, uv, dFdx(uv), dFdy(uv), p, dFdx(p), dFdy(p), false, flat0.xyz, rounded, place.w > 0.5 ? smoothed : n, edges, vec4(flat5.yzw, flat6.x), flat6.y, camera, sun);
}
