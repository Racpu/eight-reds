// The player in the rain, in the snow and after a swim, stars and coins, and cannons.
// The same as player_source, treasure_source and paint_source in gfx_metal.m
#include "game.sh"

SAMPLER2D(s_color0, 2); // The photo called metal, for cannons

uniform vec4 u_object[4]; // Camera, time; direction to the sun, kind; then of the player: wet (2), snow, feet; water, mud.
                          // Of treasures: two colors, with how much of the original shading is kept, and how dark the night is.
#define OBJECT_CAMERA u_object[0].xyz
#define OBJECT_TIME   u_object[0].w
#define OBJECT_SUN    u_object[1].xyz
#define KIND          u_object[1].w // 0, 1 or 2, in the order above

float body_hash(vec3 p)
{
	p = fract(p * vec3(0.1031, 0.1030, 0.0973));
	p += dot(p, p.yxz + vec3_splat(33.33));
	return fract((p.x + p.y) * p.z);
}
float body_noise(vec3 p)
{
	vec3 i = floor(p);
	vec3 f = fract(p);
	f = f * f * (vec3_splat(3.0) - 2.0 * f);
	vec4 a = vec4(body_hash(i), body_hash(i + vec3(1.0, 0.0, 0.0)), body_hash(i + vec3(0.0, 1.0, 0.0)), body_hash(i + vec3(1.0, 1.0, 0.0)));
	vec4 b = vec4(body_hash(i + vec3(0.0, 0.0, 1.0)), body_hash(i + vec3(1.0, 0.0, 1.0)), body_hash(i + vec3(0.0, 1.0, 1.0)), body_hash(i + vec3(1.0, 1.0, 1.0)));
	vec4 c = mix(a, b, f.z);
	vec2 d = mix(c.xz, c.yw, f.x);
	return mix(d.x, d.y, f.y);
}

// p and n are in the world, own is the place on this part of the body
vec3 weathered(vec3 c, vec3 p, vec3 n, vec3 own)
{
	vec2 wetness = u_object[2].xy;
	float snow = u_object[2].z;
	float feet = u_object[2].w;
	float water = u_object[3].x;
	float mud = u_object[3].y;
	vec3 view = normalize(OBJECT_CAMERA - p);
	vec3 light = OBJECT_SUN;
	float wet = mix(wetness.x, wetness.y, smoothstep(45.0, 75.0, p.y - feet)) * smoothstep(-4.0, 4.0, p.y - water);
	BRANCH
	if (wet > 0.0)
	{
		// Realistic wet fabric: damp cloth darkens naturally (no plastic latex shell), with fine beaded raindrops & thin sliding droplets
		float soak = smoothstep(0.0, 0.85, wet);
		float damp_patch = 0.60 * body_noise(own * 0.95) + 0.40 * body_noise(own * 2.2 + vec3_splat(7.0));
		float k = smoothstep(damp_patch - 0.22, damp_patch + 0.18, wet * 1.32 - 0.08);
		float grey = dot(c, vec3(0.3, 0.59, 0.11));
		// Soaked fabric gets deeper and slightly richer in color without looking muddy on white gloves
		vec3 wet_fabric = max(mix(vec3_splat(grey), c, 1.12), vec3_splat(0.0)) * mix(0.68, 0.86, smoothstep(0.38, 0.82, grey));
		c = mix(c, wet_fabric, k * soak * 0.88);

		vec3 half_v = normalize(light + view);
		float up_face = smoothstep(0.10, 0.72, n.y);
		float side_face = 1.0 - smoothstep(0.68, 0.96, abs(n.y));

		// Fine stationary raindrop beads sitting on his cap crown, brim, and shoulders
		vec3 b_pos = own * 1.95;
		vec3 b_cell = floor(b_pos);
		vec3 b_f = fract(b_pos) - vec3_splat(0.5);
		float b_rnd = body_hash(b_cell + vec3_splat(13.0));
		vec3 b_off = (vec3(body_hash(b_cell + vec3_splat(3.0)), body_hash(b_cell + vec3_splat(19.0)), body_hash(b_cell + vec3_splat(37.0))) - vec3_splat(0.5)) * 0.44;
		float b_rad = 0.16 + 0.12 * b_rnd;
		float bead = step(0.42, b_rnd) * (1.0 - smoothstep(b_rad * 0.45, b_rad, length(b_f - b_off))) * (0.35 + 0.65 * up_face);

		// Thin animated raindrops trickling downward along his cap sides, sleeves, and overalls
		vec3 t_pos = vec3(own.x * 1.35 + sin(p.y * 0.08 + own.z * 0.5) * 0.18, p.y * 0.24 + OBJECT_TIME * 2.2, own.z * 1.35 + cos(p.y * 0.08 + own.x * 0.5) * 0.18);
		vec3 t_cell = floor(t_pos);
		vec3 t_f = fract(t_pos) - vec3_splat(0.5);
		float t_rnd = body_hash(t_cell + vec3_splat(51.0));
		// Elongated teardrop shape: rounded bright head at bottom, delicate wet trail above
		vec3 td = vec3(t_f.x * 2.4, t_f.y * 0.85, t_f.z * 2.4);
		float drop_head = step(0.52, t_rnd) * (1.0 - smoothstep(0.16, 0.34, length(td))) * side_face;
		float trail = step(0.52, t_rnd) * (1.0 - smoothstep(0.06, 0.16, length(t_f.xz))) * smoothstep(-0.45, 0.42, t_f.y) * side_face * 0.38;

		// Micro-normal perturbation strictly inside droplets so each drop catches a crisp pinpoint specular highlight
		vec3 drop_n = normalize(n + normalize(b_f - b_off + vec3_splat(0.001)) * bead * 0.55 + vec3(t_f.x, -0.35, t_f.z) * drop_head * 0.55);
		float drop_spec = pow(saturate(dot(drop_n, half_v)), 110.0) * (bead * 0.85 + drop_head * 0.95);
		// Very gentle damp fabric sheen (subtle, never plastic/waxy) + crisp drop highlights + delicate wet trails
		float damp_sheen = pow(saturate(dot(n, half_v)), 24.0) * 0.10 + pow(1.0 - saturate(dot(n, view)), 4.0) * 0.09;
		float droplets = saturate(bead + drop_head);
		c *= 1.0 - (droplets * 0.10 + trail * 0.08) * k * soak;
		c += vec3(0.92, 0.97, 1.0) * (damp_sheen * k * soak + (drop_spec + droplets * 0.14 + trail * 0.10) * saturate(wet * 1.5)) * (vec3_splat(1.0) - 0.42 * saturate(c));
	}
	BRANCH
	if (mud > 0.0)
	{
		// Splashes first, then all of it
		float fine = body_noise(own * 0.55 + vec3_splat(5.0));
		float s = 0.50 * body_noise(own * 0.085 + vec3_splat(2.0)) + 0.32 * body_noise(own * 0.21 + vec3_splat(7.0)) + 0.18 * fine;
		float k = smoothstep(s - 0.035, s + 0.035, mud * 1.02 - 0.06);
		vec3 earth = mix(vec3(0.24, 0.15, 0.075), vec3(0.37, 0.25, 0.145), fine);
		earth *= 0.62 + 0.55 * saturate(dot(normalize(n + vec3_splat((fine - 0.5) * 0.5)), light));
		earth += vec3(0.9, 0.95, 1.0) * (0.05 + 0.20 * wetness.x) * pow(saturate(dot(n, normalize(light + view))), 22.0);
		c = mix(c, earth, 0.94 * k);
	}
	BRANCH
	if (snow > 0.0)
	{
		float grains = body_noise(own * 0.30 + vec3_splat(3.0)) - 0.5;
		float fine = body_noise(own * 1.3) - 0.5;
		float k = smoothstep(-0.05, 0.09, n.y - mix(1.12, 0.42, snow) + grains * 0.62 + fine * 0.22);
		vec3 white = vec3(0.92, 0.95, 1.0) * (0.78 + 0.26 * saturate(dot(normalize(n + vec3_splat(fine * 0.5)), light))) * (1.0 + 0.10 * fine);
		c = mix(c, white, k * 0.96);
	}
	// Hemisphere indirect lighting: sky-dome fill from above, warm ground bounce underneath, and subtle silhouette rim
	{
		float sky_str = u_object[3].z;
		float night_f = u_object[3].w;
		float hemi_m = 0.5 + 0.5 * n.y;
		float sun_n = dot(n, light);
		float fresnel_m = pow(1.0 - saturate(dot(n, view)), 3.2);
		vec3 sky_fill = mix(vec3(0.84, 0.93, 1.08), vec3(0.68, 0.78, 1.05), night_f);
		vec3 gnd_fill = mix(vec3(1.06, 0.98, 0.84), vec3(0.76, 0.80, 0.92), night_f);
		c *= mix(vec3_splat(1.0), mix(gnd_fill, sky_fill, hemi_m), (0.14 + 0.14 * (1.0 - saturate(sun_n))) * sky_str);
		c += c * gnd_fill * ((1.0 - hemi_m) * (1.0 - hemi_m) * 0.10 * sky_str);
		vec3 rim_col = mix(mix(vec3(1.0, 0.95, 0.84), vec3(1.0, 0.74, 0.44), saturate(1.0 - light.y * 2.2)), vec3(0.60, 0.76, 1.0), night_f);
		float rim_mask = fresnel_m * (0.30 + 0.70 * saturate(sun_n * 0.65 + 0.35)) * (0.35 + 0.65 * hemi_m) * sky_str;
		c += rim_col * (rim_mask * 0.14) * (vec3_splat(1.0) - 0.35 * saturate(c));
	}
	return c;
}

vec3 polished(vec3 c, vec3 p, vec3 n, bool has_normal)
{
	vec4 deep = u_object[2];
	vec4 bright = u_object[3];
	float v = max(c.r, max(c.g, c.b));
	float saturation = (v - min(c.r, min(c.g, c.b))) / max(v, 0.001);
	// The eyes of stars stay as they are
	float k = smoothstep(0.12, 0.35, saturation) * smoothstep(0.05, 0.18, v);
	float tone = pow(max(v, 0.0), deep.w);
	if (deep.w < 0.5)
	{
		// The grooves of coins are dark gold, not black
		k = 1.0;
		tone = max(tone, 0.25);
	}

	vec3 made = mix(deep.rgb, bright.rgb, smoothstep(0.32, 0.98, tone)) * (0.54 + 0.44 * tone);
	c = mix(c, made, 0.86 * k);
	if (has_normal)
	{
		c *= mix(1.0, 0.68 + 0.44 * saturate(0.30 + 0.70 * dot(n, OBJECT_SUN)), k);
		vec3 view = normalize(OBJECT_CAMERA - p);
		vec3 mirrored = reflect(-view, n);
		float shine = 0.78 * pow(saturate(dot(n, normalize(OBJECT_SUN + view))), 38.0) + 0.15 * smoothstep(0.0, 0.35, mirrored.y)
			+ 0.24 * pow(1.0 - saturate(dot(n, view)), 3.2);
		// Light that runs over it now and then
		shine += 0.44 * smoothstep(0.88, 1.0, sin(dot(p, vec3(0.021, 0.030, 0.017)) - OBJECT_TIME * 2.1));
		c += mix(bright.rgb, vec3_splat(1.0), 0.52) * shine * k * (vec3_splat(1.0) - 0.40 * saturate(c));
	}
	// They stay rich and vibrant at night without turning pale or green
	return c * mix(vec3_splat(1.0), vec3(1.55, 1.25, 1.05), bright.w * k);
}

// Glossy paint on metal, with scratches. own is the place on the object, so that scratches turn with it.
vec3 painted(vec3 c, vec3 p, vec3 n, vec3 own, vec3 dx, vec3 dy)
{
	vec3 a = abs(normalize(cross(dx, dy) + vec3(0.0, 0.0, 1e-9)));
	a = pow(a, vec3_splat(4.0));
	a /= a.x + a.y + a.z;
	float s = 1.0 / 210.0;
	vec3 w = texture2DGrad(s_color0, own.zy * s, dx.zy * s, dy.zy * s).rgb * a.x
		+ texture2DGrad(s_color0, own.xz * s, dx.xz * s, dy.xz * s).rgb * a.y
		+ texture2DGrad(s_color0, own.xy * s, dx.xy * s, dy.xy * s).rgb * a.z;
	vec3 view = normalize(OBJECT_CAMERA - p);
	float light = 0.45 + 0.75 * saturate(0.3 + 0.7 * dot(n, OBJECT_SUN));
	c *= 0.90 + 0.20 * w.r;
	float scratch = smoothstep(0.60, 0.76, w.r);
	c = mix(c, c * 1.3 + vec3_splat(0.20 * light), 0.75 * scratch);
	float up = reflect(-view, n).y;
	float fresnel = pow(1.0 - saturate(dot(n, view)), 4.0);
	float facing = saturate(dot(n, normalize(view + OBJECT_SUN)));
	float around = 0.20 + 0.25 * smoothstep(-0.7, -0.1, up) + 0.70 * smoothstep(-0.08, 0.12, up) - 0.25 * smoothstep(0.3, 0.95, up);
	float even = 1.0 - 0.6 * scratch;
	float shine = (0.035 + 0.55 * fresnel) * around * even + 0.65 * pow(facing, 130.0) * even + 0.14 * pow(facing, 16.0);
	return c + vec3(0.93, 0.97, 1.0) * shine * (vec3_splat(1.0) - saturate(c));
}

// Liquid-chrome environment reflection for Metal Mario
vec3 chrome_cap(vec3 c, vec3 p, vec3 n, vec3 own)
{
	vec3 view = normalize(OBJECT_CAMERA - p);
	vec3 r = reflect(-view, n);
	float fresnel = 0.32 + 0.68 * pow(1.0 - saturate(dot(n, view)), 3.2);
	vec3 sky_top = mix(vec3(0.32, 0.54, 0.88), max(u_object[2].rgb, vec3(0.18, 0.24, 0.36)), 0.65);
	vec3 horizon = mix(vec3(0.76, 0.84, 0.94), max(u_object[3].rgb, vec3(0.45, 0.50, 0.58)), 0.55);
	vec3 ground = vec3(0.16, 0.18, 0.22);
	float band = smoothstep(-0.35, 0.08, r.y);
	vec3 env = mix(ground, horizon, band);
	env = mix(env, sky_top, smoothstep(0.06, 0.68, r.y));
	float glare = exp(-abs(r.y - 0.04) * 14.0) * 0.42;
	float grain = (body_noise(own * 0.75) - 0.5) * 0.08;
	vec3 half_v = normalize(OBJECT_SUN + view);
	float spec = pow(saturate(dot(n, half_v)), 88.0) * 1.15 + pow(saturate(dot(n, half_v)), 16.0) * 0.24;
	float base_luma = clamp(dot(c, vec3(0.30, 0.59, 0.11)), 0.18, 1.0);
	vec3 chrome = mix(vec3(0.46, 0.50, 0.56) * base_luma, env + vec3_splat(glare), fresnel) + vec3_splat(grain);
	chrome += vec3(0.95, 0.98, 1.0) * spec;
	return saturate(chrome);
}

// Ethereal translucent frosted-crystal shimmer for Vanish Mario
vec3 vanish_cap(vec3 c, vec3 p, vec3 n, vec3 own)
{
	vec3 view = normalize(OBJECT_CAMERA - p);
	float edge = pow(1.0 - saturate(dot(n, view)), 2.4);
	float wave = 0.5 + 0.5 * sin(p.y * 0.085 - OBJECT_TIME * 4.4 + body_noise(own * 0.22) * 4.5);
	vec3 tint = u_object[2].rgb;
	vec3 half_v = normalize(OBJECT_SUN + view);
	float glint = pow(saturate(dot(n, half_v)), 36.0) * 0.65;
	vec3 out_col = mix(c * 0.78, tint * (0.85 + 0.35 * wave), 0.32 + 0.55 * edge);
	out_col += mix(tint, vec3_splat(1.0), 0.55) * (edge * 0.55 + glint);
	return saturate(out_col);
}
