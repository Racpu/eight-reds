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

uniform vec4 u_effects[4]; // [0]: footprints, occlusion, bloom, vivid; [1]: haze rgb + density;
                           // [2]: outdoor god rays, heat haze, Photo Mode DoF strength & focus dist;
                           // [3]: Castle Grand Hall skylight sunbeam center xyz + strength.

float shadow_at(vec3 p, bool on_caster)
{
	bool near_player = length(p.xz - PLAYER.xz) < 110.0 && abs(p.y - PLAYER.y) < 130.0;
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
						// A caster has no shadow on itself, but trees have, and what is above the player
						float shade = !on_caster || t.b < 0.0 ? abs(t.b) : near_player && t.r > PLAYER.y + 160.0 - MAP_CENTER.y ? t.b : 0.0;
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
float sun_shadow_at(vec3 p, vec3 geo_n, vec2 frag_xy)
{
	vec3 s_dir = normalize(SUN);
	float ndl = dot(geo_n, s_dir);
	float sun_facing = smoothstep(0.02, 0.18, ndl);
	if (sun_facing <= 0.001)
	{
		return 0.0;
	}
	// Normal offset + slope bias eliminates self-shadow acne on slopes and walls
	vec3 sp = p + geo_n * 16.0;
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
	float bias = 26.0 + 38.0 * (1.0 - saturate(ndl));
	int end_i = int(size) - 1;
	vec2 tc = (ndc * 0.5 + vec2_splat(0.5)) * size;
	float ang0 = fract(52.9829189 * fract(dot(floor(frag_xy), vec2(0.06711056, 0.00583715)))) * 6.2831853;
	float sum = 0.0;
	for (int k = 0; k < 9; k++)
	{
		float r = sqrt((float(k) + 0.5) / 9.0) * 2.4;
		float a = ang0 + float(k) * 2.3999632;
		ivec2 tap = clamp(ivec2(tc + vec2(cos(a), sin(a)) * r), ivec2(0, 0), ivec2(end_i, end_i));
		float occ = texelFetch(s_sun_shadow, tap, 0).r;
		if (occ > 1.0 && occ - my_z > bias)
		{
			sum += smoothstep(bias, bias + 36.0, occ - my_z);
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
		float shadow = 0.0;
		if (has_caster_sh)
		{
			bool on_caster = drawn.a < 0.02;
			float amount = on_caster ? 1.0 : drawn.a;
			ivec2 caster_pixel = pixel;
			ivec2 ground_pixel = pixel;
			bool edge = false;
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
			float world_sh = sun_shadow_at(world, geo_n, gl_FragCoord.xy) * 0.78;
			shadow = max(shadow, world_sh);
		}
		// Sky-bounce indirect fill inside outdoor shadows (crisp sky blue on sunny days, neutral slate in rain)
		vec3 shadow_tint = OPEN_SKY > 0.5
			? mix(vec3(0.46, 0.54, 0.72), vec3(0.42, 0.44, 0.50), RAIN)
			: vec3(0.42, 0.45, 0.54);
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
		if (depth < 1.0)
		{
			c *= 0.94 + 0.55 * caustics(world.xz + vec2_splat(world.y * 0.4), TIME_NOW) * exp(-z / 2600.0);
		}
		float murky = 0.8 * (1.0 - exp(-z / 5200.0));
		c = mix(c * mix(vec3_splat(1.0), u_under.rgb / max(u_under.g, u_under.b), 0.3), u_under.rgb, murky);
		// Volumetric underwater sun-shafts angled dynamically with the sun
		vec3 ray = world - CAMERA;
		float far_away = length(ray);
		float reach = min(far_away, 2600.0);
		float sum = 0.0;
		ray /= max(far_away, 0.001);
		float dither = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));
		vec2 sun_slant = clamp(SUN.xz / max(SUN.y, 0.38), vec2_splat(-1.1), vec2_splat(1.1));
		for (int i = 0; i < 8; i++)
		{
			float t = reach * (float(i) + dither) / 8.0;
			vec3 p = CAMERA + ray * t;
			float below = u_air.x - p.y;
			if (below > 0.0)
			{
				vec2 top = p.xz + sun_slant * below;
				float a = water_noise(top / 130.0 + TIME_NOW * vec2(0.11, 0.07)).x;
				float b = water_noise(top / 72.0 - TIME_NOW * vec2(0.08, 0.13) + vec2_splat(5.0)).x;
				sum += smoothstep(0.02, 0.72, a + 0.62 * b) * exp(-below / 2100.0 - t / 1650.0);
			}
		}
		float up_glow = pow(saturate(ray.y * 0.5 + 0.5), 2.5) * exp(-max(u_air.x - CAMERA.y, 0.0) / 2400.0) * (u_air.y > 0.0 ? 0.20 : 0.08);
		vec3 shaft_tint = mix(u_under.rgb * 0.72 + vec3(0.12, 0.18, 0.18), vec3(0.62, 0.94, 0.98), 0.35);
		c += shaft_tint * (sum / 8.0 * (u_air.y > 0.0 ? 2.35 : 1.65) + up_glow);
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
	// Volumetric sunbeams (Peach's Castle Grand Hall skylight + outdoor atmospheric god rays)
	if (u_under.a == 0.0)
	{
		vec3 view_dir = normalize(world - CAMERA);
		if (u_effects[3].w > 0.01)
		{
			// Volumetric golden light cone streaming from the ceiling skylight onto the central sun carpet
			vec3 shaft_base = u_effects[3].xyz;
			float max_t = min(depth < 1.0 ? length(world - CAMERA) : 3200.0, 3200.0);
			float dither = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));
			float beam = 0.0;
			for (int i = 0; i < 8; i++)
			{
				float t = max_t * (float(i) + dither) / 8.0;
				vec3 pt = CAMERA + view_dir * t;
				float h = pt.y - shaft_base.y;
				if (h > 5.0 && h < 1950.0)
				{
					float hfrac = saturate(h / 1950.0);
					// Gently narrows toward the ceiling skylight and spreads onto the sun medallion floor
					float rad = mix(430.0, 210.0, hfrac);
					vec2 off = pt.xz - shaft_base.xz - vec2(h * 0.04, -h * 0.03);
					float r = length(off);
					float cone = (1.0 - smoothstep(rad * 0.18, rad, r));
					// Soft fluted sunbeam rays + slow drifting dust shimmer
					float ang = atan2(off.y, off.x);
					float flutes = 0.72 + 0.28 * sin(ang * 5.0 + TIME_NOW * 0.12) * cos(ang * 3.0 - h * 0.0025);
					float motes = 0.85 + 0.15 * sin(pt.x * 0.045 + TIME_NOW * 0.8) * cos(pt.y * 0.035 - TIME_NOW * 0.5);
					float vert = smoothstep(5.0, 140.0, h) * (1.0 - smoothstep(1680.0, 1950.0, h));
					beam += cone * cone * flutes * motes * vert * (max_t / 2400.0);
				}
			}
			vec3 sun_col = vec3(1.0, 0.90, 0.64);
			c += sun_col * (beam / 8.0) * 0.34 * u_effects[3].w * (vec3_splat(1.0) - 0.55 * saturate(c));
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
	gl_FragColor = vec4(c, 1.0);
}
