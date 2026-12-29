$input v_flat0, v_flat1, v_flat2, v_flat3

#include <bgfx_shader.sh>
#include "prints.sh"

SAMPLER2D(s_tex0, 0); // The scene
SAMPLER2D(s_tex1, 1); // Its depth

// By how much it changes the ground. The last one is how strong it is.
vec4 slid(vec3 c, vec2 p, float up, float strength, vec4 b, float number, vec4 e, vec3 right)
{
	bool feet = number > 23.5;
	int kind = int(number + 0.5) - (feet ? 24 : 16);
	strength *= smoothstep(-20.0, -10.0, up) * falls(20.0, 34.0, up);
	// Pieces touch each other without a gap, and none is drawn twice
	if (strength <= 0.0 || abs(p.x) > 45.0 || p.y < -b.w + e.x * p.x || p.y >= b.w + e.y * p.x || (kind == 1 && min(c.r, min(c.g, c.b)) < 0.3))
	{
		return vec4(c, 0.0);
	}
	float s = e.z + p.y + b.w;
	int ends = int(e.w + 0.5);
	float from = ends == 1 || ends == 3 ? p.y + b.w : 1000.0;
	float to = ends >= 2 ? b.w - p.y : 1000.0;
	float end = min(from, to) - abs(p.x) * abs(p.x) / 45.0;
	strength *= smoothstep(-6.0, min(26.0, 2.0 * b.w - 1.0), end); // Also of short pieces the other end is whole
	float dark = of_kind(kind, 0.26, 0.20, 0.13, 0.17, 0.42);
	float relief = of_kind(kind, 0.50, 0.40, 0.16, 0.26, 0.46);
	float rim = of_kind(kind, 0.60, 0.55, 0.0, 0.22, 0.6);
	vec3 tint = tint_of(kind, vec3(1.0, 0.93, 0.84), vec3(0.97, 0.99, 1.025), vec3(1.02, 1.0, 0.72), vec3(1.0, 0.84, 0.66));
	vec2 h = track_height(p.x, s, rim, feet);
	vec2 slope = vec2(track_height(p.x + 1.2, s, rim, feet).x - h.x, track_height(p.x, s + 1.2, rim, feet).x - h.x) / 1.2;
	float light = clamp(-dot(slope, vec2(dot(SUN, right), dot(SUN, b.xyz))) * 5.0, -1.0, 1.0);
	float inside = h.y;
	vec3 made = c * mix(vec3_splat(1.0), tint * (1.0 - dark), inside) * (1.0 + relief * light);
	// Whatever the light: what was pushed aside is brighter, and the sides of the groove get less of the sky
	made *= 1.0 + 0.9 * relief * max(h.x, 0.0) - 0.45 * relief * smoothstep(0.0, 0.25, inside) * falls(0.35, 0.95, inside);
	made *= 1.0 + 0.5 * relief * clamp(h.x + 0.80, -0.2, 0.2) * inside;
	vec3 earth = vec3(0.42, 0.27, 0.15) * (0.25 + 1.1 * dot(c, vec3(0.3, 0.6, 0.1)));
	if (kind == 4)
	{
		float soft = smoothstep(0.02, 0.12, max(c.g - c.b, c.r - c.b)); // Not on grey stones
		made = mix(made, earth * (1.0 + 0.6 * light), 0.80 * soft * saturate(inside + 0.7 * smoothstep(0.1, 0.4, h.x)));
		made += vec3(0.09, 0.105, 0.12) * inside * falls(-0.90, -0.62, h.x); // Water in the deepest places
	}
	else if (kind == 2)
	{
		// Blades that lie in one direction shine in stripes, and some earth shows between them
		float stripes = track_noise(vec2(p.x / 2.2, s / 70.0));
		float torn = track_noise(vec2(p.x / 9.0, s / 38.0 + 60.0));
		made *= 1.0 + 0.30 * (stripes - 0.45) * inside;
		made = mix(made, earth, (feet ? 0.75 : 0.62) * inside * smoothstep(0.52, 0.80, torn));
	}
	else if (kind == 3)
	{
		made = mix(made, made * vec3(1.16, 1.13, 1.08), inside * smoothstep(0.55, 0.8, track_noise(vec2(p.x / 4.0, s / 50.0)))); // Dry earth below
	}
	return vec4(made, strength);
}

vec4 stepped(vec3 c, vec3 d, vec4 a, vec4 b, vec4 n, vec3 right)
{
	vec2 p = vec2(dot(d, right), dot(d, b.xyz)) / print_size(n.w, b.w);
	bool is_round = n.w > 7.5;
	int kind = int(n.w + 0.5) - (is_round ? 8 : 0);
	float up = dot(d, n.xyz) / (is_round ? 1.6 : 1.0);
	float strength = a.w * smoothstep(-14.0, -8.0, up) * falls(18.0, 26.0, up);
	if (max(abs(p.x), abs(p.y)) >= 1.0 || strength <= 0.0 || (kind == 1 && min(c.r, min(c.g, c.b)) < 0.3))
	{
		return vec4(c, 0.0); // Snow has none where there is something else on it
	}
	float f = print_shape(p, b.w, is_round);
	float inside = smoothstep(0.0, 0.10, f);
	float dark = of_kind(kind, 0.30, 0.24, 0.24, 0.20, 0.52);
	float relief = of_kind(kind, 0.42, 0.34, 0.0, 0.16, 0.40);
	float rim = of_kind(kind, 0.45, 0.40, 0.0, 0.15, 0.5);
	vec3 tint = tint_of(kind, vec3(1.0, 0.92, 0.82), vec3(0.93, 0.98, 1.06), vec3(1.0, 1.0, 0.8), vec3(1.0, 0.82, 0.62));
	float h = print_height(p, b.w, rim, is_round);
	vec2 slope = vec2(print_height(p + vec2(0.045, 0.0), b.w, rim, is_round) - h, print_height(p + vec2(0.0, 0.045), b.w, rim, is_round) - h) / 0.045;
	float light = clamp(-dot(slope, vec2(dot(SUN, right), dot(SUN, b.xyz))) * 0.25, -1.0, 1.0);
	vec3 made = c * mix(vec3_splat(1.0), tint * (1.0 - dark), inside) * (1.0 + relief * light);
	float bright = 0.25 + 1.1 * dot(c, vec3(0.3, 0.6, 0.1));
	if (kind == 4)
	{
		// The earth shows, and some water stays in the deepest places
		float soft = smoothstep(0.02, 0.12, max(c.g - c.b, c.r - c.b)); // Not on grey stones
		made = mix(made, vec3(0.42, 0.27, 0.15) * bright * (1.0 + 0.5 * light), 0.75 * soft * smoothstep(-0.25, 0.05, f));
		made += vec3(0.10, 0.12, 0.14) * smoothstep(0.3, 0.55, f);
	}
	else if (kind == 2 && is_round)
	{
		// Some earth between the flat blades
		made = mix(made, vec3(0.40, 0.27, 0.14) * bright, 0.42 * smoothstep(0.02, 0.35, f));
	}
	return vec4(made, strength);
}

vec4 crater(vec3 c, vec3 d, vec4 a, vec4 b, vec4 n, vec3 right)
{
	vec2 p = vec2(dot(d, right), dot(d, b.xyz)) / print_size(n.w, b.w);
	int kind = int(n.w + 0.5) - 32;
	float up = dot(d, n.xyz) / 1.6;
	float r = length(p);
	float strength = a.w * smoothstep(-16.0, -7.0, up) * falls(20.0, 30.0, up) * falls(0.86, 0.99, r);
	if (r >= 1.0 || strength <= 0.0 || (kind == 1 && min(c.r, min(c.g, c.b)) < 0.28))
	{
		return vec4(c, 0.0);
	}
	vec3 prof = crater_profile(p, b.w);
	float h = prof.x;
	float depth = prof.y;
	float bank = prof.z;
	vec2 slope = vec2(
		crater_profile(p + vec2(0.032, 0.0), b.w).x - h,
		crater_profile(p + vec2(0.0, 0.032), b.w).x - h
	) / 0.032;
	float light = clamp(-dot(slope, vec2(dot(SUN, right), dot(SUN, b.xyz))) * 0.20, -1.0, 1.0);

	// Scattered loose clumps around the outer snow/sand bank for organic blend
	float scatter = smoothstep(0.56, 0.80, track_noise(p * 17.0 + vec2_splat(b.w * 2.3)))
		* smoothstep(0.46, 0.62, r) * falls(0.76, 0.96, r);

	vec3 pit_wall = (kind == 1) ? vec3(0.44, 0.60, 0.82) : vec3(0.52, 0.38, 0.24);
	vec3 pit_core = (kind == 1) ? vec3(0.14, 0.24, 0.42) : vec3(0.24, 0.16, 0.09);
	vec3 pit_col = mix(pit_wall, pit_core, smoothstep(0.32, 0.95, depth));

	vec3 made = c * mix(vec3_splat(1.0), pit_col, smoothstep(0.04, 0.68, depth));
	// Crisp directional relief across both the steep cavity walls and the pushed-up snow collar
	float relief = (kind == 1) ? 0.48 : 0.52;
	made *= 1.0 + relief * light * (0.45 + 0.55 * saturate(depth + bank));
	// Sunlit raised snow/sand rim pushed outward around the hole + scattered clumps
	made *= 1.0 + ((kind == 1) ? 0.24 : 0.18) * bank + 0.12 * scatter;
	// Subtle deep ambient occlusion right inside the steep hole lip
	float lip_ao = smoothstep(0.08, 0.45, depth) * (1.0 - smoothstep(0.45, 0.95, depth));
	made *= 1.0 - 0.28 * lip_ao;
	return vec4(made, strength);
}

// The picture that this is drawn on has by how much the ground changes, from 0 to 2
void main()
{
	ivec2 pixel = ivec2(gl_FragCoord.xy);
	vec4 scene = texelFetch(s_tex0, pixel, 0);
	float z = distance_of(texelFetch(s_tex1, pixel, 0).r);
	vec3 world = from_view(through_screen((vec2(pixel) + vec2_splat(0.5)) / PICTURE_SIZE) * z);
	vec3 right = cross(v_flat2.xyz, v_flat1.xyz);
	vec3 d = world - v_flat0.xyz;
	vec3 c = max(scene.rgb, vec3_splat(0.004));
	vec4 made;
	if (v_flat2.w > 31.5)
	{
		made = crater(c, d, v_flat0, v_flat1, v_flat2, right);
	}
	else if (v_flat2.w > 15.5)
	{
		made = slid(c, vec2(dot(d, right), dot(d, v_flat1.xyz)), dot(d, v_flat2.xyz), v_flat0.w, v_flat1, v_flat2.w, v_flat3, right);
	}
	else
	{
		made = stepped(c, d, v_flat0, v_flat1, v_flat2, right);
	}
	float strength = saturate(made.a * scene.a);
	if (strength <= 0.0)
	{
		discard;
	}
	gl_FragColor = vec4(mix(vec3_splat(1.0), made.rgb / c, strength) * 0.5, 1.0);
}
