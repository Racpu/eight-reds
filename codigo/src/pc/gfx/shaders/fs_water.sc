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
vec2 wave_slope(vec2 p, float footprint)
{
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
	return slope;
}

// What the surface mirrors: the scene where it is on the screen, the sky elsewhere
vec3 reflection(vec3 from, vec3 dir, float dither)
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
			vec2 edge = smoothstep(vec2_splat(0.0), vec2_splat(0.08), uv) * smoothstep(vec2_splat(0.0), vec2_splat(0.08), vec2_splat(1.0) - uv);
			result = mix(sky, texture2DLod(s_behind, uv, 0.0).rgb, edge.x * edge.y);
			found = true;
			break;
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
	vec2 slope = wave_slope(p.xz, footprint);

	// The ground is seen a little out of place
	float room = min((ground_z / surface_z - 1.0) * away, 100.0);
	vec2 bend = seen(vec3(slope.x, 0.0, slope.y)).xy * room * 0.9 / (surface_z * TAN_HALF_FOV) * vec2(0.5 / ASPECT, 0.5 * SCREEN_UP);
	vec2 there = here + clamp(bend, vec2_splat(-0.03), vec2_splat(0.03));
	float bent_z = behind_z(there);
	if (bent_z > surface_z)
	{
		ground_z = bent_z;
	}
	else
	{
		there = here; // Something in front of the water
	}
	vec3 ground_color = texture2DLod(s_behind, there, 0.0).rgb;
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
			ground_color *= 1.0 + caustics(ground.xz + SUN.xz * deep * 0.6, TIME_NOW) * (0.25 + 0.65 * sunlight) * smoothstep(4.0, 60.0, deep) * exp(-deep / 420.0)
			                      * saturate(1.5 - footprint / 40.0);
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
					mirrored = mix(mirrored, reflection(from, normalize(seen(dir)), dither), exact);
				}
				result = mix(result, mirrored, fresnel);
				seen_ground *= 1.0 - fresnel;
			}

			float glint = saturate(dot(reflect(-view, bumped), SUN));
			float shine = pow(glint, 220.0) * mix(1.25, 0.35, smoothstep(0.15, 0.6, max(wind, RAIN))) + pow(glint, 22.0) * 0.14;
			vec3 sun_tint = mix(vec3(1.0, 0.96, 0.86), vec3(1.0, 0.72, 0.42), saturate(1.0 - SUN.y * 2.2));
			result += shine * sunlight * sun_tint;
			// Soft moonlit & starlight shimmer across calm water at night
			float night_amt = saturate(1.0 - (DAY_LIGHT.r + DAY_LIGHT.g) * 0.75);
			if (night_amt > 0.05 && OPEN_SKY > 0.5)
			{
				float moon_sparkle = pow(saturate(dot(reflect(-view, bumped), normalize(vec3(-0.35, 0.52, -0.78)))), 64.0);
				result += vec3(0.55, 0.72, 1.0) * moon_sparkle * night_amt * 0.32 * (1.0 - 0.8 * RAIN);
			}

			// Foam where it meets the shore and whatever stands in it
			vec2 q = p.xz / 46.0;
			float bubbles = 0.5 + 0.5 * water_noise(q + slope * 3.0 + vec2_splat(TIME_NOW * 0.18)).x;
			float fine = 0.5 + 0.5 * water_noise(q * 3.1 - vec2_splat(TIME_NOW * 0.25)).x;
			float swell = 0.5 + 0.5 * sin(TIME_NOW * 1.1 + 3.0 * water_noise(p.xz / 420.0).x);
			float reach = 9.0 + 16.0 * swell;
			float foam = falls(0.25, 1.0, min(deep, thickness * 0.6) / reach + 0.75 * bubbles) * (0.55 + 0.45 * fine);
			result = mix(result, vec3(0.93, 0.97, 1.0) * (0.55 + 0.4 * max(OPEN_SKY, shade.g * 0.5)), foam * 0.5 * saturate(1.5 - footprint / 30.0));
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
		// Falling water. The game moves the texture along x.
		vec2 q = tex.yx;
		float wide = flow_noise(q * vec2(7.0, 3.0), 3.0);
		float thin = flow_noise(q * vec2(26.0, 5.0) + vec2(4.0, 0.0), 5.0);
		float drops = flow_noise(q * vec2(61.0, 19.0), 19.0);
		float white = smoothstep(0.42, 0.95, 0.5 * wide + 0.38 * thin + 0.26 * drops);
		vec3 falling = mix(ground_color, body * (0.75 + 0.5 * thin), 0.78);
		falling = mix(falling, vec3(0.92, 0.96, 1.0) * (vec3_splat(0.5) + 0.5 * shade), 0.18 + 0.72 * white);
		result = mix(result, falling, steep);
		seen_ground = mix(seen_ground, 0.2, steep);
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
