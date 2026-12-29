$input v_tex, v_fog, v_input1, v_place, v_side, v_camera

// Waves, reflections and depth: the same as water_source in gfx_metal.m
#include <bgfx_shader.sh>
#include "scene.sh"
#include "waves.sh"

SAMPLER2D(s_tex0, 0);   // The original texture
SAMPLER2D(s_behind, 2); // The scene without the water
SAMPLER2D(s_behind_depth, 3);
SAMPLER2D(s_coarse, 4); // Its depth, smaller

uniform vec4 u_water[3]; // Average color of the texture, 1 with fog; color of the sky; 1 if the texture is shaded by the level,
                         // and the level of the image that has the average color instead, or 0

#define SKY u_water[1].rgb

float behind_z(vec2 uv)
{
	float d = texelFetch(s_behind_depth, ivec2(min(saturate(uv) * PICTURE_SIZE, PICTURE_SIZE - vec2_splat(1.0))), 0).r;
	return d >= 1.0 ? 1e6 : distance_of(d);
}
float coarse_z(vec2 uv)
{
	float d = texelFetch(s_coarse, ivec2(saturate(uv) * (floor(PICTURE_SIZE / 4.0) - vec2_splat(1.0))), 0).r;
	return d >= 1.0 ? 1e6 : distance_of(d);
}

// How the height of the water changes along x and z
vec2 wave_slope(vec3 wp, float footprint)
{
	vec2 p = wp.xz;
	vec2 slope = vec2_splat(0.0);
	float storm = 1.0 + 0.8 * RAIN + 0.9 * smoothstep(0.2, 0.8, WIND * OPEN_SKY);
	LOOP
	for (int i = 0; i < 5; i++)
	{
		float size = i == 0 ? 640.0 : i == 1 ? 300.0 : i == 2 ? 145.0 : i == 3 ? 70.0 : 33.0;
		float steepness = i == 0 || i == 3 ? 0.030 : i == 4 ? 0.022 : 0.034;
		float n = float(i);
		float fade = saturate(1.6 - footprint * 4.0 / size);
		if (fade > 0.0)
		{
			// Two layers that move across each other. Large waves are faster.
			float speed = TIME_NOW * 9.0 * sqrt(size) / size;
			vec2 dir = vec2(cos(n * 1.9), sin(n * 1.9));
			vec2 across = vec2(-dir.y, dir.x);
			vec2 q = p / size;
			vec2 a = water_noise(q + dir * speed + vec2_splat(n * 7.3)).yz;
			vec2 b = a * 0.4;
			if (i < 4)
			{
				b = water_noise(q * 1.23 - (dir * 0.6 + across * 0.8) * speed + vec2_splat(n * 3.1 + 50.0)).yz;
			}
			slope += (a + b) * steepness * fade * storm;
		}
	}
	// Rings around raindrops
	float rings = saturate(1.5 - footprint / 5.0) * RAIN;
	if (rings > 0.0)
	{
		for (int layer = 0; layer < 2; layer++)
		{
			float l = float(layer);
			vec2 q = p / 62.0 + vec2_splat(l * 0.47);
			vec2 cell = floor(q);
			float start = water_hash(cell + vec2_splat(l * 31.0));
			float t = TIME_NOW * 1.3 + start;
			float turn = floor(t);
			float age = t - turn;
			vec2 center = vec2_splat(0.3) + 0.4 * vec2(water_hash(cell + vec2_splat(turn * 7.0)), water_hash(cell.yx + vec2_splat(turn * 13.0 + 3.0)));
			vec2 away = (q - cell - center) * 62.0;
			float r = length(away);
			float front = r - age * 19.0;
			float falls_here = water_hash(cell + vec2_splat(turn * 3.0 + 11.0)) < 0.45 ? 0.17 : 0.0;
			slope += away / max(r, 0.5) * sin(front * 1.1) * exp(-front * front * 0.06) * (1.0 - age) * falls_here * rings;
		}
	}
	// Interactive expanding concentric ripples & swimming wake around Mario only when breaking the water surface
	float near_surf = falls(24.0, 74.0, abs(PLAYER.y + 42.0 - wp.y));
	if (near_surf > 0.005)
	{
		vec2 d_pl = p - PLAYER.xz;
		float r_pl = length(d_pl);
		if (r_pl < 260.0 && r_pl > 1.0)
		{
			vec2 dir_pl = d_pl / r_pl;
			float env = near_surf * falls(185.0, 260.0, r_pl) * smoothstep(8.0, 24.0, r_pl);
			float w1 = sin(r_pl * 0.22 - TIME_NOW * 6.4) * exp(-r_pl * 0.011);
			float w2 = sin(r_pl * 0.44 - TIME_NOW * 9.8) * exp(-r_pl * 0.018) * 0.45;
			slope += dir_pl * (w1 + w2) * 0.095 * env;
		}
	}
	return slope;
}

// What the surface mirrors: only geometry ABOVE the water plane (never underwater Mario or the lakebed)
vec3 reflection(vec3 from, vec3 dir, float water_y, float dither)
{
	float up = dot(dir, AXIS_Y);
	// The sky is brighter near the horizon
	vec3 sky = SKY * (OPEN_SKY > 0.0 ? mix(1.05, 0.72, saturate(up)) : 1.0);
	float t = 0.0;
	float one_step = 16.0 + from.z * 0.02;
	bool found = false;
	vec3 result = sky;
	LOOP
	for (int i = 0; i < 15; i++)
	{
		float before = t;
		t += one_step * (i == 0 ? 0.3 + dither : 1.0);
		vec3 at = from + dir * t;
		vec2 uv = on_screen(at);
		if (at.z < NEAR_Z || uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0)
		{
			break;
		}
		float z = coarse_z(uv);
		if (at.z > z && at.z - z < one_step * 2.0 + 25.0)
		{
			float a = before;
			float b = t;
			LOOP
			for (int k = 0; k < 5; k++)
			{
				float m = 0.5 * (a + b);
				vec3 mid = from + dir * m;
				if (mid.z > behind_z(on_screen(mid)))
				{
					b = m;
				}
				else
				{
					a = m;
				}
			}
			uv = on_screen(from + dir * b);
			float hit_z = behind_z(uv);
			vec3 hit_world = from_view(through_screen(uv) * hit_z);
			// Ignore underwater hits (like underwater Mario or the pool floor) so they never ghost-reflect on top
			if (hit_z < FAR_Z && hit_world.y > water_y + 10.0)
			{
				vec2 edge = smoothstep(vec2_splat(0.0), vec2_splat(0.08), uv) * smoothstep(vec2_splat(0.0), vec2_splat(0.08), vec2_splat(1.0) - uv);
				float above_fade = smoothstep(water_y + 10.0, water_y + 32.0, hit_world.y);
				result = mix(sky, texture2DLod(s_behind, uv, 0.0).rgb, edge.x * edge.y * above_fade);
				found = true;
				break;
			}
		}
		one_step *= 1.45;
	}
	if (!found && dir.z > 0.05)
	{
		vec2 uv = on_screen(dir * 1000.0);
		vec2 edge = smoothstep(vec2_splat(0.0), vec2_splat(0.1), uv) * smoothstep(vec2_splat(0.0), vec2_splat(0.1), vec2_splat(1.0) - uv);
		float visible = edge.x * edge.y;
		if (visible > 0.0 && behind_z(uv) > FAR_Z)
		{
			result = mix(sky, texture2DLod(s_behind, uv, 0.0).rgb, visible);
		}
	}
	return result;
}

// Noise that repeats after a whole number of units in y
float flow_noise(vec2 p, float period)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	f = f * f * (vec2_splat(3.0) - 2.0 * f);
	float y0 = i.y - period * floor(i.y / period);
	float y1 = i.y + 1.0 - period * floor((i.y + 1.0) / period);
	return mix(mix(water_hash(vec2(i.x, y0)), water_hash(vec2(i.x + 1.0, y0)), f.x),
	           mix(water_hash(vec2(i.x, y1)), water_hash(vec2(i.x + 1.0, y1)), f.x), f.y);
}

// The alpha is how much of the ground is seen through the water, for the effects that are added to it later
vec4 water_color(vec3 shade, vec2 tex, vec3 p, vec3 side, vec3 camera, vec2 pixel)
{
	vec3 to = p - camera;
	float away = length(to);
	vec3 view = -to / max(away, 0.001);
	float footprint = max(length(dFdx(p)), length(dFdy(p)));
	vec3 image = texture2D(s_tex0, tex).rgb;
	float dither = fract(52.9829189 * fract(dot(floor(pixel), vec2(0.06711056, 0.00583715))));
	vec3 n = normalize(side);
	if (dot(n, view) < 0.0)
	{
		n = -n;
	}
	vec3 body = u_water[0].rgb; // The color comes from the original
	if (u_water[2].y > 0.5)
	{
		body = texture2DLod(s_tex0, vec2_splat(0.5), u_water[2].y).rgb;
	}
	body *= shade;
	float brightest = max(max(body.r, max(body.g, body.b)), 0.01);

	vec3 from = seen(to);
	vec2 here = pixel / PICTURE_SIZE;
	float surface_z = max(from.z, 1.0);
	float ground_z = behind_z(here);
	// The effects give the scene the light of the time of day, except where they find the sky
	bool in_sky = ground_z > FAR_Z;
	float steep = falls(0.45, 0.8, abs(n.y));
	vec2 slope = wave_slope(p, footprint);

	// The ground is seen a little out of place; never bend across underwater character silhouettes (alpha == 0) so Mario never duplicates
	float room = min((ground_z / surface_z - 1.0) * away, 80.0);
	vec2 bend = seen(vec3(slope.x, 0.0, slope.y)).xy * room * 0.55 / (surface_z * TAN_HALF_FOV) * vec2(0.5 / ASPECT, 0.5 * SCREEN_UP);
	vec2 there = here + clamp(bend, vec2_splat(-0.014), vec2_splat(0.014));
	vec4 orig_behind = texture2DLod(s_behind, here, 0.0);
	vec4 bent_behind = texture2DLod(s_behind, there, 0.0);
	float bent_z = behind_z(there);
	if (bent_z > surface_z && orig_behind.a > 0.05 && bent_behind.a > 0.05)
	{
		ground_z = bent_z;
	}
	else
	{
		there = here; // Keep underwater Mario and characters crisp without ghost copies
		bent_behind = orig_behind;
	}
	vec3 ground_color = bent_behind.rgb;
	if (ground_z > FAR_Z)
	{
		ground_color /= max(DAY_LIGHT, vec3_splat(0.1)); // It has it already
	}
	float thickness = max(ground_z / surface_z - 1.0, 0.0) * away;
	vec3 ground = p + to * max(ground_z / surface_z - 1.0, 0.0);
	float deep = abs(p.y - ground.y);

	vec3 result = vec3_splat(0.0);
	float seen_ground = 1.0;
	BRANCH
	if (steep < 1.0)
	{
		bool below = n.y < 0.0;
		vec3 bumped = normalize(vec3(-slope.x, 1.0, -slope.y)) * (below ? -1.0 : 1.0);
		float facing = saturate(dot(bumped, view));

		if (below)
		{
			// From under water, the world above is only seen when looking up steeply
			float window = smoothstep(0.35, 0.72, facing);
			float glitter = smoothstep(0.02, 0.16, slope.x + slope.y);
			result = mix(body * 0.75, ground_color * mix(vec3_splat(1.0), body / brightest, 0.35), 0.15 + 0.7 * window);
			result += glitter * (0.10 + 0.22 * window) * (vec3_splat(0.5) + body);
			seen_ground = 0.15 + 0.7 * window;
		}
		else
		{
			float wind = WIND * OPEN_SKY;
			float light = 0.86 + 0.3 * (dot(bumped, SUN) - SUN.y);
			vec3 hue = body / brightest;
			float sunlight = OPEN_SKY * (1.0 - 0.85 * RAIN);
			vec2 c_uv = ground.xz + SUN.xz * deep * 0.65;
			float c_g = caustics(c_uv, TIME_NOW);
			float c_r = caustics(c_uv + vec2(3.8, 1.4), TIME_NOW);
			float c_b = caustics(c_uv - vec2(3.8, 1.4), TIME_NOW);
			vec3 c_rgb = mix(vec3(c_r, c_g, c_b), vec3_splat(c_g), 0.42);
			float c_fade = (0.30 + 0.78 * sunlight) * smoothstep(3.0, 52.0, deep) * exp(-deep / 640.0) * saturate(1.5 - footprint / 40.0);
			ground_color *= vec3_splat(1.0) + c_rgb * c_fade;
			vec3 through = exp(-thickness * (vec3_splat(1.12) - hue) / 420.0);
			float murky = 1.0 - exp(-thickness / 620.0);
			float detail = dot(image * shade - body, vec3_splat(0.33));
			result = mix(ground_color * through, body * light + vec3_splat(detail * 0.35), murky);
			seen_ground = 1.0 - murky;

			// Waves that are too small to see still make the mirror less perfect far away
			vec3 mirror = normalize(vec3(-slope.x * 0.7, 1.0, -slope.y * 0.7));
			vec3 dir = reflect(-view, mirror);
			dir.y = max(dir.y, 0.02);
			float fresnel = 0.03 + 0.97 * pow(1.0 - saturate(dot(mirror, view)), 5.0);
			fresnel = min(fresnel, 0.72) * smoothstep(0.0, 25.0, thickness);
			BRANCH
			if (fresnel > 0.01)
			{
				// From above so little is mirrored that the color of the sky will do
				vec3 mirrored = SKY * (OPEN_SKY > 0.0 ? mix(1.05, 0.72, saturate(dir.y)) : 1.0);
				float exact = smoothstep(0.035, 0.065, fresnel);
				BRANCH
				if (exact > 0.0)
				{
					mirrored = mix(mirrored, reflection(from, normalize(seen(dir)), p.y, dither), exact);
				}
				result = mix(result, mirrored, fresnel);
				seen_ground *= 1.0 - fresnel;
			}

			// Specular glint aligned to the real Sun by day/sunset and seamlessly to the real Moon at night
			float night_amt = saturate(1.0 - (DAY_LIGHT.r + DAY_LIGHT.g) * 0.75);
			float glint = saturate(dot(reflect(-view, bumped), SUN));
			float shine = pow(glint, mix(220.0, 96.0, night_amt)) * mix(1.25, 0.35, smoothstep(0.15, 0.6, max(wind, RAIN)))
			              + pow(glint, 22.0) * mix(0.14, 0.07, night_amt);
			vec3 day_tint = mix(vec3(1.0, 0.96, 0.86), vec3(1.0, 0.72, 0.42), saturate(1.0 - SUN.y * 2.2));
			vec3 glint_tint = mix(day_tint, vec3(0.58, 0.74, 1.0) * 0.55, night_amt);
			result += shine * sunlight * glint_tint;

			// Foam where it meets the shore and whatever stands in it
			vec2 q = p.xz / 46.0;
			float bubbles = 0.5 + 0.5 * water_noise(q + slope * 3.0 + vec2_splat(TIME_NOW * 0.18)).x;
			float fine = 0.5 + 0.5 * water_noise(q * 3.1 - vec2_splat(TIME_NOW * 0.25)).x;
			float swell = 0.5 + 0.5 * sin(TIME_NOW * 1.1 + 3.0 * water_noise(p.xz / 420.0).x);
			float reach = 9.0 + 16.0 * swell;
			float foam = falls(0.25, 1.0, min(deep, thickness * 0.6) / reach + 0.75 * bubbles) * (0.55 + 0.45 * fine);
			// Frothy wading/swimming foam collar around Mario where he breaks the water surface
			float pl_surf = falls(42.0, 108.0, abs(PLAYER.y + 42.0 - p.y));
			if (pl_surf > 0.01)
			{
				float pl_r = length(p.xz - PLAYER.xz);
				float pl_ring = falls(18.0, 56.0, pl_r) * smoothstep(6.0, 22.0, pl_r);
				float pl_wave = 0.55 + 0.45 * sin(pl_r * 0.34 - TIME_NOW * 7.2);
				foam = max(foam, pl_ring * pl_surf * (0.45 + 0.55 * fine) * pl_wave * 0.85);
			}
			result = mix(result, vec3(0.93, 0.97, 1.0) * (0.55 + 0.4 * max(OPEN_SKY, shade.g * 0.5)), foam * 0.5 * saturate(1.5 - footprint / 30.0));
			// Floating lily pads with notched leaves & occasional tiny blossoms in calm shallow outdoor water
			float lily_fade = saturate(1.6 - footprint / 16.0) * smoothstep(14.0, 48.0, deep) * (1.0 - smoothstep(140.0, 260.0, deep))
			                  * smoothstep(0.42, 0.14, wind) * step(0.5, OPEN_SKY) * smoothstep(0.85, 0.35, RAIN);
			BRANCH
			if (lily_fade > 0.01 && body.g > body.r * 1.02)
			{
				// Keep clear right where Mario is swimming
				float away_pl = smoothstep(55.0, 120.0, length(p.xz - PLAYER.xz));
				vec2 lp = p.xz + slope * 14.0;
				// Organic clusters along calm banks rather than uniform coverage
				float cluster = 0.5 + 0.5 * water_noise(lp / 460.0 + vec2(3.7, 9.1)).x;
				vec2 cell = floor(lp / 108.0);
				vec2 cf = lp / 108.0 - cell;
				float h0 = water_hash(cell + vec2(17.0, 43.0));
				float h1 = water_hash(cell + vec2(71.0, 13.0));
				float h2 = water_hash(cell + vec2(29.0, 89.0));
				float h3 = water_hash(cell + vec2(53.0, 61.0));
				float present = step(0.52, cluster + 0.34 * (h0 - 0.5)) * step(0.46, h0) * lily_fade * away_pl;
				if (present > 0.01)
				{
					vec2 center = vec2(0.28 + 0.44 * h1, 0.28 + 0.44 * h2);
					vec2 dp = (cf - center) * 108.0;
					float pad_r = 14.0 + 13.0 * h3;
					float r = length(dp);
					float ang = atan2(dp.y, dp.x);
					float notch_a = h1 * 6.2831853;
					float da = abs(fract((ang - notch_a) / 6.2831853 + 0.5) - 0.5) * 6.2831853;
					float edge_wobble = pad_r * (0.94 + 0.06 * sin(ang * 5.0 + h2 * 6.28));
					float notch_mask = smoothstep(0.14, 0.32, da + smoothstep(0.0, pad_r * 0.22, r) * 0.05);
					// Soft dark shadow directly under the floating leaf in the water
					float sh_r = length(dp - SUN.xz * 7.0);
					float under_sh = (1.0 - smoothstep(edge_wobble * 0.85, edge_wobble * 1.12, sh_r)) * present * 0.36;
					result *= 1.0 - under_sh;
					float pad_mask = (1.0 - smoothstep(edge_wobble - 1.4, edge_wobble + 0.8, r)) * notch_mask * present;
					if (pad_mask > 0.01)
					{
						float veins = 0.5 + 0.5 * cos(ang * 10.0 + r * 0.14);
						float radial = saturate(r / max(pad_r, 1.0));
						vec3 pad_col = mix(vec3(0.18, 0.42, 0.12), vec3(0.28, 0.54, 0.16), radial * 0.75 + veins * 0.20);
						pad_col *= 1.0 - 0.18 * smoothstep(0.80, 1.0, radial);
						float pad_lit = 0.62 + 0.42 * saturate(dot(normalize(vec3(-slope.x * 0.4, 1.0, -slope.y * 0.4)), SUN));
						pad_col *= pad_lit;
						// Occasional delicate pale-pink / cream water-lily blossom in the pad center
						if (h3 > 0.74)
						{
							float petal_r = pad_r * 0.30 * (0.78 + 0.22 * cos(ang * 6.0 + h0 * 6.28));
							float flower_m = 1.0 - smoothstep(petal_r - 0.8, petal_r + 0.5, r);
							float heart_m = 1.0 - smoothstep(pad_r * 0.07, pad_r * 0.13, r);
							vec3 bloom_col = mix(vec3(0.98, 0.82, 0.88), vec3(1.0, 0.96, 0.90), h2);
							bloom_col = mix(bloom_col, vec3(1.0, 0.82, 0.20), heart_m) * (0.75 + 0.30 * pad_lit);
							pad_col = mix(pad_col, bloom_col, flower_m);
						}
						result = mix(result, pad_col, pad_mask);
						seen_ground = mix(seen_ground, 1.0, pad_mask);
					}
				}
			}
			float far_foam = saturate(1.6 - footprint / 34.0);
			if (wind > 0.22 && far_foam > 0.0)
			{
				// The wind breaks the highest waves into thin streaks of foam
				vec2 blow = vec2(0.94, 0.34);
				vec2 s = vec2(dot(p.xz, blow), dot(p.xz, vec2(-blow.y, blow.x))) + slope * 90.0;
				float crest = water_noise(vec2(s.x / 210.0 - TIME_NOW * 0.5, s.y / 420.0)).x;
				vec2 t = vec2(s.x / 58.0 - TIME_NOW * 0.6, s.y / 13.0);
				float torn = water_noise(t).x * 0.6 + water_noise(vec2(t.x * 1.6 + t.y * 0.9 + 3.0, t.y * 1.7 - t.x * 0.7 + 3.0)).x * 0.4;
				float white = smoothstep(0.12, 0.65, crest) * smoothstep(-0.05, 0.65, torn) * smoothstep(20.0, 120.0, deep) * smoothstep(0.22, 0.6, wind);
				result = mix(result, vec3(0.90, 0.95, 0.98) * (0.45 + 0.45 * shade.g), white * 0.42 * far_foam);
			}
		}
	}
	if (steep > 0.0)
	{
		// Realistic world-space rushing waterfall (consistent fine detail on both huge cliffs like TTM and small streams)
		vec2 h_norm = normalize(vec2(n.x, n.z) + vec2(1e-5, 0.0));
		float across = dot(p.xz, vec2(-h_norm.y, h_norm.x));
		float fine_fade = saturate(1.8 - footprint / 18.0);
		float micro_fade = saturate(1.6 - footprint / 9.0);

		// Multi-scale downward-falling water sheets, turbulent ribbons, aerated threads, and spray droplets
		vec3 s1 = water_noise(vec2(across / 110.0, p.y / 320.0 + TIME_NOW * 2.20));
		vec3 s2 = water_noise(vec2(across / 42.0 + s1.y * 0.42, p.y / 145.0 + TIME_NOW * 4.10));
		vec3 s3 = water_noise(vec2(across / 16.5 + s2.y * 0.32, p.y / 68.0 + TIME_NOW * 6.80));
		vec3 s4 = water_noise(vec2(across / 7.5 - s2.y * 0.20, p.y / 30.0 + TIME_NOW * 9.20));

		float v1 = 0.5 + 0.5 * s1.x;
		float v2 = 0.5 + 0.5 * s2.x;
		float v3 = (0.5 + 0.5 * s3.x) * fine_fade + 0.5 * (1.0 - fine_fade);
		float v4 = (0.5 + 0.5 * s4.x) * micro_fade + 0.5 * (1.0 - micro_fade);

		// Refracted wet cliff / underwater floor behind thinner water curtains
		vec2 wf_bend = vec2(s2.y * 0.65 + s3.y * 0.35 * fine_fade, (s1.z * 0.5 + s2.z * 0.5)) * 0.011;
		vec2 wf_uv = here + clamp(wf_bend, vec2_splat(-0.02), vec2_splat(0.02));
		vec3 wf_behind = behind_z(wf_uv) > surface_z ? texture2DLod(s_behind, wf_uv, 0.0).rgb : ground_color;
		if (ground_z > FAR_Z)
		{
			wf_behind /= max(DAY_LIGHT, vec3_splat(0.1));
		}

		// Perturbed rushing-water normal for Fresnel sky sheen and sunlight sparkle
		vec3 tangent = vec3(-h_norm.y, 0.0, h_norm.x);
		float dx_wf = (s1.y * 0.25 + s2.y * 0.45 + s3.y * 0.30 * fine_fade) * 0.65;
		float dy_wf = (s1.z * 0.20 + s2.z * 0.40 + s3.z * 0.25 * fine_fade) * 0.38;
		vec3 wf_n = normalize(n - tangent * dx_wf - vec3(0.0, dy_wf, 0.0));
		float wf_fresnel = 0.06 + 0.62 * pow(1.0 - saturate(dot(wf_n, view)), 3.2);
		float wf_sunlight = OPEN_SKY * (1.0 - 0.85 * RAIN);
		float wf_glint = pow(saturate(dot(reflect(-view, wf_n), SUN)), 56.0) * 0.85 + pow(saturate(dot(reflect(-view, wf_n), SUN)), 14.0) * 0.14;
		vec3 wf_sun_tint = mix(vec3(1.0, 0.97, 0.90), vec3(1.0, 0.78, 0.50), saturate(1.0 - SUN.y * 2.2));

		// Translucent rushing turquoise-blue water body + crisp aerated whitewater ribbons + falling mist spray
		float curtain = saturate(0.28 + 0.52 * v1 + 0.28 * v2);
		float ribbons = smoothstep(0.46, 0.88, 0.42 * v1 + 0.38 * v2 + 0.28 * v3);
		float spray = smoothstep(0.58, 0.94, 0.45 * v3 + 0.55 * v4) * micro_fade;
		// Churning frothy whitewater where the waterfall plunges near rock/pool floor, plus soft edge feathering
		float plunge_churn = falls(0.0, 115.0, thickness + (v1 - 0.5) * 48.0 + (v2 - 0.5) * 26.0) * (0.55 + 0.45 * v3);
		float foam_amt = saturate(ribbons * 0.72 + spray * 0.34 + plunge_churn * 0.68);
		float edge_soft = smoothstep(0.0, 22.0, thickness + v2 * 16.0);

		vec3 water_tint = mix(body * vec3(0.70, 0.88, 1.02), body * vec3(0.86, 0.96, 1.08), v2) * (0.68 + 0.36 * saturate(0.35 + 0.65 * dot(wf_n, SUN)));
		vec3 falling = mix(wf_behind * mix(vec3_splat(1.0), body / brightest, 0.38), water_tint, saturate(curtain * 0.72));
		falling = mix(falling, SKY * (OPEN_SKY > 0.0 ? 0.92 : 0.75), wf_fresnel * 0.45 * (1.0 - foam_amt * 0.6));
		falling += wf_glint * wf_sunlight * wf_sun_tint * (0.45 + 0.55 * v3);
		vec3 foam_col = vec3(0.94, 0.97, 1.0) * (vec3_splat(0.52) + 0.48 * shade) * (0.85 + 0.22 * saturate(dot(wf_n, SUN)));
		falling = mix(falling, foam_col, foam_amt * 0.88);
		// Feather razor-sharp polygon seams against rock/pool
		falling = mix(wf_behind, falling, saturate(edge_soft + foam_amt * 0.55));

		result = mix(result, falling, steep);
		seen_ground = mix(seen_ground, clamp(1.0 - saturate(curtain * 0.58 + foam_amt * 0.42), 0.10, 0.62), steep);
	}
	if (in_sky)
	{
		result = min(result, vec3_splat(1.0)) * DAY_LIGHT;
	}
	return vec4(result, clamp(seen_ground, 0.06, 0.94)); // 0 and 1 are for what is not water
}

void main()
{
	vec4 color = water_color(u_water[2].x > 0.5 ? v_input1.rgb : vec3_splat(1.0), v_tex, v_place, v_side, v_camera, gl_FragCoord.xy);
	if (u_water[0].w > 0.5)
	{
		color.rgb = mix(color.rgb, v_fog.rgb, v_fog.a);
	}
	gl_FragColor = color;
}
