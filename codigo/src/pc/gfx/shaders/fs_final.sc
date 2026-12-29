$input v_tex

#include "occlusion.sh"
#include "waves.sh"

SAMPLER2D(s_tex0, 0);  // The scene
SAMPLER2D(s_tex1, 1);  // Its depth
SAMPLER2D(s_shadows, 2);
SAMPLER2D(s_marks, 3); // Half of how much footprints change the ground
SAMPLER2D(s_occlusion, 4);
SAMPLER2D(s_bloom, 5);
SAMPLER2D(s_sun_shadow, 6);

uniform vec4 u_under; // Color of the water that the camera is in, and 1
uniform vec4 u_air;   // Height of its surface, 1 with a bright sky above it. Size of the shadow map, and bitmask (1=casters, 2=world sun)

uniform vec4 u_effects[5]; // [0]: footprints, occlusion, bloom, vivid; [1]: haze rgb + density;
                           // [2]: outdoor god rays, heat haze, Photo Mode DoF strength & focus dist;
                           // [3]: Castle Grand Hall skylight sunbeam center xyz + strength;
                           // [4]: Photo Mode color filter id, night amount, 0, 0.

float shadow_at(vec3 p, bool on_caster)
{
	bool near_player = length(p.xz - PLAYER.xz) < 75.0 && abs(p.y - PLAYER.y) < 120.0;
	float size = u_air.z;
	vec2 middle = (p.xz - MAP_CENTER.xz) / MAP_SIZE * 0.5 + vec2_splat(0.5);
	float sum = 0.0;
	float weights = 0.001;
	if (middle.x > 0.0 && middle.y > 0.0 && middle.x < 1.0 && middle.y < 1.0)
	{
		vec4 around = texture2DLod(s_shadows, middle, 6.0);
		if (around.a > 0.0002) // Not on most of the screen
		{
			float y = p.y - MAP_CENTER.y;
			float above = y - around.g / around.a;
			// Towards the sun from here
			vec2 at = ((p.xz - clamp(above, -200.0, 500.0) * LEAN - MAP_CENTER.xz) / MAP_SIZE * 0.5 + vec2_splat(0.5)) * size - vec2_splat(0.5);
			float radius = clamp(1.7 + 0.007 * (around.r / around.a - y), 1.7, 3.6);
			ivec2 first = ivec2(ceil(at - vec2_splat(radius)));
			ivec2 last = ivec2(floor(at + vec2_splat(radius)));
			int end = int(size);
			LOOP
			for (int j = first.y; j <= last.y; j++)
			{
				LOOP
				for (int i = first.x; i <= last.x; i++)
				{
					float raw_w = max(0.0, 1.0 - length(vec2(float(i), float(j)) - at) / radius);
					float w = raw_w * raw_w * (3.0 - 2.0 * raw_w);
					weights += w;
					if (w > 0.0 && i >= 0 && j >= 0 && i < end && j < end)
					{
						vec4 t = texelFetch(s_shadows, ivec2(i, j), 0);
						// Ground receives all shadows; Mario receives tree shadows (t.b < 0) and overhead casters;
						// tree canopies do NOT self-shadow from the 2D shadow map (eliminates leaf shadow flicker while moving!)
						float shade = !on_caster ? abs(t.b) : near_player ? (t.b < 0.0 ? abs(t.b) : (t.r > PLAYER.y + 160.0 - MAP_CENTER.y ? t.b : 0.0)) : 0.0;
						// Not on what is higher than the caster, nor through the ground to the floor below
						sum += w * shade * smoothstep(3.0, 12.0, t.r - y) * smoothstep(-190.0, -90.0, y - t.g);
					}
				}
			}
		}
	}
	return sum / weights;
}

// Soft 9-tap rotated PCF directional shadow lookup for outdoor architecture, cliffs, and bridges
// On characters (on_caster == true, e.g. Mario/enemies/birds), avoids faceted 2x2 dFdx/dFdy geo_n
// normal jitter completely so curved faces, noses, ears, and gloves shade smoothly with ZERO blocky acne!
float sun_shadow_at(vec3 p, vec3 geo_n, vec2 frag_xy, bool on_caster)
{
	vec3 s_dir = normalize(SUN);
	float ndl = on_caster ? 1.0 : dot(geo_n, s_dir);
	float sun_facing = on_caster ? 1.0 : smoothstep(0.02, 0.18, ndl);
	if (sun_facing <= 0.001)
	{
		return 0.0;
	}
	// Architecture offsets along surface normal to stop wall self-acne; characters aren't in s_sun_shadow so offset smoothly toward the sun!
	vec3 sp = on_caster ? (p + s_dir * 14.0) : (p + geo_n * 16.0);
	vec3 s_right = normalize(cross(vec3(0.0, 1.0, 0.0), s_dir));
	vec3 s_up = cross(s_dir, s_right);
	float size = u_air.z;
	float area = 5600.0;
	float texel = (2.0 * area) / size;
	vec2 origin_su = floor(vec2(dot(MAP_CENTER, s_right), dot(MAP_CENTER, s_up)) / texel) * texel;
	float origin_z = dot(MAP_CENTER, s_dir);
	vec2 ndc = (vec2(dot(sp, s_right), dot(sp, s_up)) - origin_su) / area;
	float edge_fade = 1.0 - smoothstep(0.84, 0.99, max(abs(ndc.x), abs(ndc.y)));
	if (edge_fade <= 0.001)
	{
		return 0.0;
	}
	float my_z = dot(sp, s_dir) - origin_z + 16000.0;
	float bias = on_caster ? 44.0 : (26.0 + 38.0 * (1.0 - saturate(ndl)));
	float feather = on_caster ? 56.0 : 36.0;
	float pcf_rad = on_caster ? 3.0 : 2.4;
	int end_i = int(size) - 1;
	vec2 tc = (ndc * 0.5 + vec2_splat(0.5)) * size;
	float ang0 = fract(52.9829189 * fract(dot(floor(frag_xy), vec2(0.06711056, 0.00583715)))) * 6.2831853;
	float sum = 0.0;
	for (int k = 0; k < 9; k++)
	{
		float r = sqrt((float(k) + 0.5) / 9.0) * pcf_rad;
		float a = ang0 + float(k) * 2.3999632;
		ivec2 tap = clamp(ivec2(tc + vec2(cos(a), sin(a)) * r), ivec2(0, 0), ivec2(end_i, end_i));
		float occ = texelFetch(s_sun_shadow, tap, 0).r;
		if (occ > 1.0 && occ - my_z > bias)
		{
			sum += smoothstep(bias, bias + feather, occ - my_z);
		}
	}
	return (sum / 9.0) * edge_fade * sun_facing * (1.0 - 0.55 * RAIN);
}

void main()
{
	ivec2 pixel = ivec2(gl_FragCoord.xy);
	ivec2 last = ivec2(PICTURE_SIZE) - ivec2(1, 1);
	if (u_under.a > 0.0)
	{
		// Light bends in moving water
		float t = TIME_NOW;
		vec2 at = gl_FragCoord.xy / PICTURE_SIZE.y * 9.0;
		vec2 wave = vec2(sin(at.y * 1.7 + t * 1.6) + sin(at.y * 0.9 - t * 1.1), sin(at.x * 1.4 + t * 1.3)) * PICTURE_SIZE.y * 0.0011;
		pixel = ivec2(clamp(gl_FragCoord.xy + wave, vec2_splat(0.0), PICTURE_SIZE - vec2_splat(1.0)));
	}
	else if (u_effects[2].y > 0.0)
	{
		// Subtle rising thermal heat haze in lava levels (LLL, BitFS, Bowser 2)
		float t = TIME_NOW * 2.8;
		float raw_d = texelFetch(s_tex1, pixel, 0).r;
		float dist_h = raw_d < 1.0 ? distance_of(raw_d) : 6000.0;
		float fade = smoothstep(350.0, 2200.0, dist_h) * u_effects[2].y;
		vec2 at = gl_FragCoord.xy / PICTURE_SIZE.y * 16.0;
		vec2 sh = vec2(sin(at.y * 2.1 - t * 1.9 + at.x * 0.7), cos(at.x * 1.6 - t * 1.4)) * PICTURE_SIZE.y * 0.00085 * fade;
		pixel = ivec2(clamp(gl_FragCoord.xy + sh, vec2_splat(0.0), PICTURE_SIZE - vec2_splat(1.0)));
	}
	vec4 drawn = texelFetch(s_tex0, pixel, 0);
	vec3 c = drawn.rgb;
	float depth = texelFetch(s_tex1, pixel, 0).r;
	float z = distance_of(depth);
	// Photo Mode Bokeh Depth of Field (smooth 8-tap Poisson disk around focal distance)
	if (u_effects[2].z > 0.01)
	{
		float focus_z = max(u_effects[2].w, 120.0);
		float coc = saturate(abs(z - focus_z) / max(focus_z * 0.85, 320.0)) * u_effects[2].z;
		if (coc > 0.04)
		{
			float rad = coc * PICTURE_SIZE.y * 0.011;
			vec3 acc = c;
			float wsum = 1.0;
			for (int k = 0; k < 8; k++)
			{
				float ang = float(k) * 0.78539816 + 0.35;
				float rr = (k % 2 == 0) ? 1.0 : 0.56;
				ivec2 tap = ivec2(clamp(vec2(pixel) + vec2(cos(ang), sin(ang)) * rad * rr, vec2_splat(0.0), PICTURE_SIZE - vec2_splat(1.0)));
				float td = texelFetch(s_tex1, tap, 0).r;
				float tz = td < 1.0 ? distance_of(td) : 16000.0;
				float tcoc = saturate(abs(tz - focus_z) / max(focus_z * 0.85, 320.0));
				float w = (tz >= z - 45.0) ? 1.0 : tcoc;
				acc += texelFetch(s_tex0, tap, 0).rgb * w;
				wsum += w;
			}
			c = acc / wsum;
		}
	}
	if (u_effects[0].x > 0.0)
	{
		c *= texelFetch(s_marks, pixel, 0).rgb * (255.0 / 128.0);
	}
	vec3 world = from_view(through_screen((vec2(pixel) + vec2_splat(0.5)) / PICTURE_SIZE) * z);
	vec3 geo_n = normalize(cross(dFdx(world), dFdy(world)) + vec3(0.0, 1e-6, 0.0));
	if (dot(geo_n, CAMERA - world) < 0.0)
	{
		geo_n = -geo_n;
	}

	if (u_air.w > 0.5 && depth < 1.0)
	{
		bool has_caster_sh = (u_air.w < 1.5 || u_air.w > 2.5);
		bool has_sun_sh = (u_air.w > 1.5 && OPEN_SKY > 0.5);
		bool on_caster = drawn.a < 0.02;
		bool edge = false;
		float shadow = 0.0;
		if (has_caster_sh)
		{
			float amount = on_caster ? 1.0 : drawn.a;
			ivec2 caster_pixel = pixel;
			ivec2 ground_pixel = pixel;
			if (!on_caster && drawn.a < 0.95)
			{
				// The edge of a caster, or else water
				float most = 0.0;
				for (int i = 0; i < 4; i++)
				{
					ivec2 side = i == 0 ? ivec2(-1, 0) : i == 1 ? ivec2(1, 0) : i == 2 ? ivec2(0, -1) : ivec2(0, 1);
					ivec2 next = clamp(pixel + side, ivec2(0, 0), last);
					float a = texelFetch(s_tex0, next, 0).a;
					if (a == 0.0)
					{
						edge = true;
						caster_pixel = next;
					}
					if (a > most)
					{
						most = a;
						ground_pixel = next;
					}
				}
			}
			// Do not project underwater Mario's shadow onto the water surface right above him
			bool water_above_player = !on_caster && !edge && drawn.a < 0.95 && PLAYER.y < world.y + 45.0
			                          && length(world.xz - PLAYER.xz) < 160.0;
			// The color of an edge is partly that of the caster and partly that of what is behind it, and so is its shadow.
			// With only one of them there would be bright dots around trees.
			if (!water_above_player)
			{
				LOOP
				for (int j = 0; j < (edge ? 2 : 1); j++)
				{
					bool caster = edge ? j == 0 : on_caster;
					vec3 place = world;
					if (edge)
					{
						ivec2 at = j == 0 ? caster_pixel : ground_pixel;
						place = from_view(through_screen((vec2(at) + vec2_splat(0.5)) / PICTURE_SIZE) * distance_of(texelFetch(s_tex1, at, 0).r));
					}
					float part = !edge ? amount : j == 0 ? 1.0 - drawn.a : drawn.a;
					shadow += shadow_at(place, caster) * part * (caster ? 0.85 : 1.0);
				}
			}
		}
		if (has_sun_sh)
		{
			bool is_char = on_caster || edge;
			float world_sh = sun_shadow_at(world, geo_n, gl_FragCoord.xy, is_char) * (is_char ? 0.56 : 0.78);
			shadow = max(shadow, world_sh);
		}
		// Sky-bounce indirect fill inside outdoor shadows (crisp sky blue on sunny days, cleaner warm-neutral on characters!)
		vec3 shadow_tint = OPEN_SKY > 0.5
			? mix(vec3(0.46, 0.54, 0.72), vec3(0.42, 0.44, 0.50), RAIN)
			: vec3(0.42, 0.45, 0.54);
		if (on_caster || edge)
		{
			shadow_tint = mix(shadow_tint, vec3(0.56, 0.58, 0.68), 0.35);
		}
		c *= mix(vec3_splat(1.0), shadow_tint, shadow * SHADE);
	}
	if (depth < 1.0)
	{
		c *= DAY_LIGHT;
	}
	BRANCH
	if (u_effects[0].y > 0.0 && depth < 1.0)
	{
		// Between the nearest ones, but only those at a similar distance
		vec2 place = gl_FragCoord.xy / PICTURE_SIZE * HALF_SIZE - vec2_splat(0.5);
		vec2 part = fract(place);
		ivec2 corner = ivec2(floor(place));
		ivec2 last_half = ivec2(HALF_SIZE) - ivec2(1, 1);
		float sum = 0.0;
		float weights = 0.0001;
		for (int i = 0; i < 4; i++)
		{
			ivec2 side = ivec2(i % 2, i / 2);
			vec2 s = texelFetch(s_occlusion, clamp(corner + side, ivec2(0, 0), last_half), 0).rg;
			float w = similar(s.g, z) * (0.02 + (side.x == 1 ? part.x : 1.0 - part.x) * (side.y == 1 ? part.y : 1.0 - part.y));
			sum += s.r * w;
			weights += w;
		}
		if (weights > 0.002)
		{
			// Water hides the corners of the ground. The edges of objects also have some alpha, but only one pixel of it.
			float ground = drawn.a;
			if (ground >= 0.03 && ground <= 0.97)
			{
				for (int j = 0; j < 4; j++)
				{
					ivec2 aside = j == 0 ? ivec2(-2, 0) : j == 1 ? ivec2(2, 0) : j == 2 ? ivec2(0, -2) : ivec2(0, 2);
					float a = texelFetch(s_tex0, clamp(pixel + aside, ivec2(0, 0), last), 0).a;
					ground = a < 0.03 || a > 0.97 ? 1.0 : ground;
				}
			}
			c *= mix(1.0, sum / weights, ground < 0.03 ? 1.0 : ground);
		}
	}
	if (u_under.a > 0.0)
	{
		vec2 sun_slant = clamp(SUN.xz / max(SUN.y, 0.38), vec2_splat(-1.1), vec2_splat(1.1));
		float uw_night = u_effects[4].y;
		float uw_sun_str = u_air.y > 0.0 ? (1.0 - 0.65 * RAIN) : mix(0.45, 0.30, uw_night);
		if (depth < 1.0)
		{
			// Chromatic prism solar caustics projected along true sun direction onto underwater floors & walls
			float below_w = max(u_air.x - world.y, 0.0);
			vec2 c_uv = world.xz + sun_slant * below_w * 0.42 + vec2_splat(world.y * 0.22);
			float c_g = caustics(c_uv, TIME_NOW);
			float c_r = caustics(c_uv + vec2(4.2, 1.8), TIME_NOW);
			float c_b = caustics(c_uv - vec2(4.2, 1.8), TIME_NOW);
			vec3 c_prism = mix(vec3(c_r, c_g, c_b), vec3_splat(c_g), 0.36);
			float up_catch = 0.22 + 0.78 * saturate(dot(geo_n, normalize(SUN)));
			float c_atten = exp(-below_w / 2100.0) * exp(-z / 2800.0) * up_catch * uw_sun_str;
			vec3 c_tint = mix(vec3(0.86, 1.00, 1.04), vec3(0.56, 0.74, 1.00), uw_night);
			c *= vec3_splat(0.92) + c_prism * c_tint * (0.78 * c_atten);
		}
		float murky = 0.8 * (1.0 - exp(-z / 5200.0));
		c = mix(c * mix(vec3_splat(1.0), u_under.rgb / max(u_under.g, u_under.b), 0.3), u_under.rgb, murky);
		// Volumetric underwater sun-shafts (12 dithered steps angled dynamically with the real sun/moon)
		vec3 ray = world - CAMERA;
		float far_away = length(ray);
		float reach = min(far_away, 2800.0);
		float sum = 0.0;
		ray /= max(far_away, 0.001);
		float dither = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));
		for (int i = 0; i < 12; i++)
		{
			float t = reach * (float(i) + dither) / 12.0;
			vec3 p = CAMERA + ray * t;
			float below = u_air.x - p.y;
			if (below > 0.0)
			{
				vec2 top = p.xz + sun_slant * below;
				float a = water_noise(top / 135.0 + TIME_NOW * vec2(0.11, 0.07)).x;
				float b = water_noise(top / 72.0 - TIME_NOW * vec2(0.08, 0.13) + vec2_splat(5.0)).x;
				sum += smoothstep(0.04, 0.70, a + 0.62 * b) * exp(-below / 2200.0 - t / 1750.0);
			}
		}
		float up_glow = pow(saturate(ray.y * 0.5 + 0.5), 2.5) * exp(-max(u_air.x - CAMERA.y, 0.0) / 2400.0) * (u_air.y > 0.0 ? 0.22 : 0.09);
		vec3 day_shaft = mix(u_under.rgb * 0.65 + vec3(0.16, 0.24, 0.22), vec3(0.68, 0.96, 0.98), 0.42);
		vec3 night_shaft = mix(u_under.rgb * 0.55, vec3(0.40, 0.58, 0.92), 0.45);
		vec3 shaft_tint = mix(day_shaft, night_shaft, uw_night);
		c += shaft_tint * (sum / 12.0 * (u_air.y > 0.0 ? 2.55 : 1.50) * uw_sun_str + up_glow);
	}
	else if (u_effects[1].w > 0.0 && depth < 1.0)
	{
		float amount = z * u_effects[1].w;
		c = mix(c, u_effects[1].rgb, 0.7 * (1.0 - exp(-amount * sqrt(amount))));
	}
	if (u_effects[0].z > 0.0)
	{
		c += texture2DLod(s_bloom, gl_FragCoord.xy / PICTURE_SIZE, 0.0).rgb * 0.28 * (vec3_splat(1.0) - c);
	}
	// Polished marble floor screen-space reflections & volumetric sunbeams inside Peach's Castle + outdoor god rays
	if (u_under.a == 0.0)
	{
		vec3 view_dir = normalize(world - CAMERA);
		// Glossy polished marble floor reflections inside Peach's Castle (all floors, excluding red carpet & characters)
		if (u_effects[3].w > 0.05 && depth < 1.0 && drawn.a > 0.5 && geo_n.y > 0.90 && z < 3400.0)
		{
			float is_carpet = smoothstep(0.10, 0.28, c.r - max(c.g, c.b));
			float is_marble = (1.0 - is_carpet) * smoothstep(0.14, 0.42, max(c.r, max(c.g, c.b)));
			float fresnel = pow(1.0 - saturate(dot(geo_n, -view_dir)), 2.4);
			float refl_amt = is_marble * (0.09 + 0.34 * fresnel) * (1.0 - smoothstep(2200.0, 3400.0, z));
			if (refl_amt > 0.01)
			{
				vec3 rdir = normalize(reflect(view_dir, geo_n));
				vec3 refl_col = vec3_splat(0.0);
				float refl_hit = 0.0;
				float step_dists[6];
				step_dists[0] = 65.0;
				step_dists[1] = 155.0;
				step_dists[2] = 285.0;
				step_dists[3] = 460.0;
				step_dists[4] = 690.0;
				step_dists[5] = 980.0;
				for (int s = 0; s < 6; s++)
				{
					vec3 sp = world + rdir * step_dists[s];
					vec3 sv = seen(sp - CAMERA);
					if (sv.z <= NEAR_Z + 10.0)
					{
						continue;
					}
					vec2 suv = on_screen(sv);
					if (suv.x < 0.02 || suv.x > 0.98 || suv.y < 0.02 || suv.y > 0.98)
					{
						continue;
					}
					ivec2 spix = ivec2(clamp(suv * PICTURE_SIZE, vec2_splat(0.0), PICTURE_SIZE - vec2_splat(1.0)));
					float sd = texelFetch(s_tex1, spix, 0).r;
					if (sd < 1.0)
					{
						float sz = distance_of(sd);
						float diff = sv.z - sz;
						if (diff > -18.0 && diff < 260.0)
						{
							// Soft 3-tap blur for natural satin-polished marble sheen
							vec3 s0 = texelFetch(s_tex0, spix, 0).rgb;
							vec3 s1 = texelFetch(s_tex0, clamp(spix + ivec2(2, 0), ivec2(0, 0), last), 0).rgb;
							vec3 s2 = texelFetch(s_tex0, clamp(spix + ivec2(0, 2), ivec2(0, 0), last), 0).rgb;
							float edge = smoothstep(0.02, 0.14, min(min(suv.x, 1.0 - suv.x), min(suv.y, 1.0 - suv.y)));
							refl_col = (s0 * 0.5 + s1 * 0.25 + s2 * 0.25) * DAY_LIGHT;
							refl_hit = edge * (1.0 - smoothstep(140.0, 260.0, max(diff, 0.0)));
							break;
						}
					}
				}
				// Soft skylight sheen fallback when reflected ray looks straight up
				vec3 env_fallback = mix(vec3(0.42, 0.44, 0.52), vec3(0.86, 0.80, 0.66), saturate(rdir.y));
				vec3 final_refl = mix(env_fallback * 0.35, refl_col, refl_hit);
				c = mix(c, final_refl, refl_amt * (0.35 + 0.65 * refl_hit));
			}
		}

		if (u_effects[3].w > 0.45)
		{
			// Volumetric light cone streaming from the Grand Hall skylight onto the central Sun Medallion
			// u_effects[3].w encodes lighting mood: ~0.90 day gold, ~0.75 sunset amber, ~0.60 moonbeam silver-blue
			vec3 shaft_base = u_effects[3].xyz;
			float is_moon = 1.0 - smoothstep(0.62, 0.70, u_effects[3].w);
			float is_sunset = smoothstep(0.68, 0.74, u_effects[3].w) * (1.0 - smoothstep(0.80, 0.87, u_effects[3].w));
			vec3 sun_col = mix(mix(vec3(1.0, 0.91, 0.66), vec3(1.0, 0.64, 0.34), is_sunset), vec3(0.56, 0.74, 1.0), is_moon);
			float beam_str = mix(0.38, 0.28, is_moon);
			float max_t = min(depth < 1.0 ? length(world - CAMERA) : 3200.0, 3200.0);
			float dither = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));
			float beam = 0.0;
			for (int i = 0; i < 12; i++)
			{
				float t = max_t * (float(i) + dither) / 12.0;
				vec3 pt = CAMERA + view_dir * t;
				float h = pt.y - shaft_base.y;
				if (h > 5.0 && h < 1950.0)
				{
					float hfrac = saturate(h / 1950.0);
					float rad = mix(445.0, 215.0, hfrac);
					vec2 off = pt.xz - shaft_base.xz - vec2(h * 0.04, -h * 0.03);
					float r = length(off);
					float cone = (1.0 - smoothstep(rad * 0.14, rad, r));
					float ang = atan2(off.y, off.x);
					float flutes = 0.68 + 0.32 * sin(ang * 6.0 + TIME_NOW * 0.14) * cos(ang * 4.0 - h * 0.0028);
					float motes = 0.82 + 0.18 * sin(pt.x * 0.048 + TIME_NOW * 0.85) * cos(pt.y * 0.038 - TIME_NOW * 0.55);
					float vert = smoothstep(5.0, 125.0, h) * (1.0 - smoothstep(1680.0, 1950.0, h));
					beam += cone * cone * flutes * motes * vert * (max_t / 2300.0);
				}
			}
			c += sun_col * (beam / 12.0) * beam_str * (vec3_splat(1.0) - 0.52 * saturate(c));

			// Luminous sunlit pool directly on the central Sun Medallion floor
			if (depth < 1.0 && geo_n.y > 0.85 && abs(world.y - shaft_base.y) < 42.0)
			{
				float fr = length(world.xz - shaft_base.xz);
				float pool_glow = (1.0 - smoothstep(140.0, 440.0, fr));
				float rays = 0.82 + 0.18 * sin(atan2(world.z - shaft_base.z, world.x - shaft_base.x) * 8.0 + TIME_NOW * 0.18);
				c += sun_col * pool_glow * pool_glow * rays * 0.24 * (vec3_splat(1.0) - 0.45 * saturate(c));
			}

			// Princess's Secret Slide stained glass window: diagonal pastel rose/gold/sky light shaft & floor projection
			vec3 sg_win = vec3(-7178.0, 1140.0, -5989.0);
			if (length(CAMERA.xz - sg_win.xz) < 2500.0)
			{
				vec3 sg_dir = normalize(vec3(0.56, -0.44, 0.70));
				vec3 sg_right = normalize(cross(vec3(0.0, 1.0, 0.0), sg_dir));
				vec3 sg_up = cross(sg_dir, sg_right);
				vec3 sg_beam = vec3_splat(0.0);
				for (int i = 0; i < 8; i++)
				{
					float t = max_t * (float(i) + dither) / 8.0;
					vec3 pt = CAMERA + view_dir * t;
					vec3 rel = pt - sg_win;
					float along = dot(rel, sg_dir);
					if (along > -60.0 && along < 960.0 && pt.y > 812.0)
					{
						float u = dot(rel, sg_right) / mix(220.0, 320.0, saturate(along / 960.0));
						float v = dot(rel, sg_up) / mix(270.0, 360.0, saturate(along / 960.0));
						float mask = (1.0 - smoothstep(0.35, 1.0, length(vec2(u, v))));
						float fade = smoothstep(-40.0, 90.0, along) * (1.0 - smoothstep(680.0, 960.0, along));
						// Peach's stained glass palette: sky-blue border, crown gold top, rose-pink dress center
						vec3 stain = mix(vec3(0.45, 0.78, 1.0), vec3(1.0, 0.56, 0.74), smoothstep(0.65, 0.15, abs(u)));
						stain = mix(stain, vec3(1.0, 0.86, 0.42), smoothstep(0.15, 0.65, v));
						sg_beam += stain * mask * mask * fade * (max_t / 1900.0);
					}
				}
				c += (sg_beam / 8.0) * mix(0.42, 0.24, is_moon) * (vec3_splat(1.0) - 0.50 * saturate(c));

				// Crisp colorful stained-glass caustic projected onto the room floor below the window (y ~ 819)
				if (depth < 1.0 && geo_n.y > 0.85 && abs(world.y - 819.0) < 45.0)
				{
					vec3 frel = world - sg_win;
					float falong = dot(frel, sg_dir);
					if (falong > 120.0 && falong < 1100.0)
					{
						float fu = dot(frel, sg_right) / 285.0;
						float fv = dot(frel, sg_up) / 310.0;
						float fr2 = length(vec2(fu, fv));
						float fmask = (1.0 - smoothstep(0.45, 1.02, fr2));
						float lead = 0.80 + 0.20 * cos(fu * 10.0) * cos(fv * 10.0);
						vec3 fcol = mix(vec3(0.42, 0.76, 1.0), vec3(1.0, 0.52, 0.74), smoothstep(0.62, 0.12, abs(fu)));
						fcol = mix(fcol, vec3(1.0, 0.88, 0.38), smoothstep(0.10, 0.60, fv));
						c += fcol * fmask * fmask * lead * mix(0.44, 0.22, is_moon) * (vec3_splat(1.0) - 0.40 * saturate(c));
					}
				}
			}
		}
		if (u_effects[2].x > 0.01 && OPEN_SKY > 0.5)
		{
			// Outdoor golden atmospheric forward-scattering god rays locked strictly to the visible sun disc
			vec3 true_sun = dot(u_effects[3].xyz, u_effects[3].xyz) > 0.1 ? normalize(u_effects[3].xyz) : normalize(SUN);
			float sun_vis = smoothstep(-0.08, 0.06, true_sun.y);
			if (sun_vis > 0.005)
			{
				float align = saturate(dot(view_dir, true_sun));
				vec3 s_right = normalize(cross(vec3(0.0, 1.0, 0.0), true_sun) + vec3(0.001, 0.0, 0.0));
				vec3 s_up = cross(true_sun, s_right);
				vec2 s_off = vec2(dot(view_dir, s_right), dot(view_dir, s_up));
				float ang_dist = length(s_off);
				float ray_ang = atan2(s_off.y, s_off.x);
				// Smoothly fade spoke modulation near the center of the sun disc so there is no pinwheel artifact
				float soft_rays = 0.78 + 0.22 * sin(ray_ang * 9.0 + TIME_NOW * 0.14) * cos(ray_ang * 5.0 - TIME_NOW * 0.09);
				float shafts = mix(1.0, soft_rays, smoothstep(0.05, 0.28, ang_dist));
				float dist_fade = depth < 1.0 ? smoothstep(280.0, 2400.0, z) : 1.0;
				float scatter = (pow(align, 7.0) * 0.20 + pow(align, 32.0) * 0.26) * shafts * dist_fade * sun_vis * u_effects[2].x * (1.0 - 0.85 * RAIN);
				vec3 ray_tint = mix(vec3(1.0, 0.93, 0.76), vec3(1.0, 0.68, 0.36), saturate(1.0 - max(true_sun.y, 0.0) * 2.6));
				c += ray_tint * scatter * (vec3_splat(1.0) - 0.62 * saturate(c));
			}
		}
	}
	if (RAIN > 0.0 && u_under.a == 0.0)
	{
		float grey = dot(c, vec3(0.299, 0.587, 0.114));
		c = mix(c, grey * vec3(0.80, 0.85, 0.92), (depth < 1.0 ? 0.42 : 0.78) * RAIN); // Mostly the sky
	}
	if (u_effects[0].w > 0.0)
	{
		// Smooth eye-adaptation exposure + ACES Filmic tone mapping curve for rich cinema highlights & readable shadows
		c *= u_effects[0].w;
		vec3 x = max(c, vec3_splat(0.0));
		vec3 aces = saturate((x * (2.51 * x + vec3_splat(0.03))) / (x * (2.43 * x + vec3_splat(0.59)) + vec3_splat(0.14)));
		c = mix(saturate(c), aces, 0.38);
		float grey = dot(c, vec3(0.299, 0.587, 0.114));
		float saturation = max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b));
		c = saturate(mix(vec3_splat(grey), c, 1.0 + 0.20 * (1.0 - saturation)));
		c = mix(c, c * c * (vec3_splat(3.0) - 2.0 * c), 0.16 * smoothstep(0.05, 0.4, grey));
	}
	// Photo Mode real-time color grading filter presets (1=Golden, 2=Cool Alpine, 3=Cinema, 4=Vivid, 5=Noir)
	int p_filt = int(u_effects[4].x + 0.5);
	if (p_filt > 0)
	{
		float luma = dot(c, vec3(0.299, 0.587, 0.114));
		if (p_filt == 1)
		{
			// Warm Golden Hour
			c = saturate(c * vec3(1.09, 1.01, 0.87) + vec3(0.025, 0.010, -0.010));
		}
		else if (p_filt == 2)
		{
			// Cool Crisp Alpine
			c = saturate(c * vec3(0.91, 0.99, 1.11) + vec3(-0.010, 0.005, 0.022));
		}
		else if (p_filt == 3)
		{
			// Cinematic Teal & Amber Film
			vec3 shadow_c = vec3(0.03, 0.07, 0.11);
			vec3 high_c = vec3(1.06, 0.99, 0.88);
			c = mix(c * 0.90 + shadow_c, c * high_c, smoothstep(0.12, 0.82, luma));
			c = saturate(mix(c, c * c * (vec3_splat(3.0) - 2.0 * c), 0.22));
		}
		else if (p_filt == 4)
		{
			// Vivid Storybook
			c = saturate(mix(vec3_splat(luma), c, 1.32) * 1.03);
		}
		else
		{
			// Classic High-Contrast Noir
			float bw = saturate(mix(luma, luma * luma * (3.0 - 2.0 * luma), 0.45));
			c = vec3(bw * 1.02, bw * 1.00, bw * 0.96);
		}
	}
	gl_FragColor = vec4(c, 1.0);
}
