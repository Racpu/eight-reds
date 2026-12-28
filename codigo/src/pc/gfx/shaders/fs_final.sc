$input v_tex

#include "occlusion.sh"
#include "waves.sh"

SAMPLER2D(s_tex0, 0);  // The scene
SAMPLER2D(s_tex1, 1);  // Its depth
SAMPLER2D(s_shadows, 2);
SAMPLER2D(s_marks, 3); // Half of how much footprints change the ground
SAMPLER2D(s_occlusion, 4);
SAMPLER2D(s_bloom, 5);

uniform vec4 u_under; // Color of the water that the camera is in, and 1
uniform vec4 u_air;   // Height of its surface, 1 with a bright sky above it. Size of the shadow map, and 1 if there is one.

uniform vec4 u_effects[2]; // 1 for each of footprints, occlusion, bloom and vivid colors. Color of the haze, and how much of it there is.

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
					float w = max(0.0, 1.0 - length(vec2(float(i), float(j)) - at) / radius);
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
	vec4 drawn = texelFetch(s_tex0, pixel, 0);
	vec3 c = drawn.rgb;
	if (u_effects[0].x > 0.0)
	{
		c *= texelFetch(s_marks, pixel, 0).rgb * (255.0 / 128.0);
	}
	float depth = texelFetch(s_tex1, pixel, 0).r;
	float z = distance_of(depth);
	vec3 world = from_view(through_screen((vec2(pixel) + vec2_splat(0.5)) / PICTURE_SIZE) * z);

	if (u_air.w > 0.0 && depth < 1.0)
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
		// The color of an edge is partly that of the caster and partly that of what is behind it, and so is its shadow.
		// With only one of them there would be bright dots around trees.
		float shadow = 0.0;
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
		c *= mix(vec3_splat(1.0), vec3(0.40, 0.42, 0.49), shadow * SHADE);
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
		// Light that comes down between the waves
		vec3 ray = world - CAMERA;
		float far_away = length(ray);
		float reach = min(far_away, 2400.0);
		float sum = 0.0;
		ray /= max(far_away, 0.001);
		float dither = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));
		for (int i = 0; i < 6; i++)
		{
			float t = reach * (float(i) + dither) / 6.0;
			vec3 p = CAMERA + ray * t;
			float below = u_air.x - p.y;
			if (below > 0.0)
			{
				vec2 top = p.xz + vec2(0.65, 0.63) * below;
				float a = water_noise(top / 125.0 + TIME_NOW * vec2(0.10, 0.07)).x;
				float b = water_noise(top / 74.0 - TIME_NOW * vec2(0.08, 0.12) + vec2_splat(5.0)).x;
				sum += smoothstep(0.05, 0.75, a + 0.6 * b) * exp(-below / 1900.0 - t / 1500.0);
			}
		}
		c += (u_under.rgb * 0.7 + vec3(0.10, 0.13, 0.13)) * sum / 6.0 * (u_air.y > 0.0 ? 2.0 : 1.5);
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
	if (RAIN > 0.0 && u_under.a == 0.0)
	{
		float grey = dot(c, vec3(0.299, 0.587, 0.114));
		c = mix(c, grey * vec3(0.80, 0.85, 0.92), (depth < 1.0 ? 0.42 : 0.78) * RAIN); // Mostly the sky
	}
	if (u_effects[0].w > 0.0)
	{
		// A little more contrast and color, without making strong colors stronger
		float grey = dot(c, vec3(0.299, 0.587, 0.114));
		float saturation = max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b));
		c = saturate(mix(vec3_splat(grey), c, 1.0 + 0.22 * (1.0 - saturation)));
		c = mix(c, c * c * (vec3_splat(3.0) - 2.0 * c), 0.25 * smoothstep(0.05, 0.4, grey)); // Dark places stay readable
	}
	gl_FragColor = vec4(c, 1.0);
}
