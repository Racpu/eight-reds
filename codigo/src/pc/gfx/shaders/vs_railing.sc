$input a_position, i_data0, i_data1, i_data2
$output v_world, v_direction, v_leaf, v_light

#include <bgfx_shader.sh>
#include "scene.sh"

// Height and radius of a turned post, from the foot to the handrail
vec2 profile(int ring)
{
	if (ring < 6)
	{
		return ring < 3 ? (ring < 1 ? vec2(0.000, 11.0) : ring < 2 ? vec2(0.055, 11.0) : vec2(0.075, 9.6))
		                : (ring < 4 ? vec2(0.105, 9.8) : ring < 5 ? vec2(0.130, 8.0) : vec2(0.160, 4.9));
	}
	if (ring < 12)
	{
		return ring < 9 ? (ring < 7 ? vec2(0.215, 5.0) : ring < 8 ? vec2(0.300, 7.0) : vec2(0.400, 9.4))
		                : (ring < 10 ? vec2(0.500, 11.0) : ring < 11 ? vec2(0.590, 11.2) : vec2(0.670, 9.7));
	}
	return ring < 15 ? (ring < 13 ? vec2(0.740, 7.0) : ring < 14 ? vec2(0.790, 5.0) : vec2(0.820, 5.0))
	                 : (ring < 16 ? vec2(0.840, 7.4) : ring < 17 ? vec2(0.880, 7.4) : ring < 18 ? vec2(0.905, 9.8) : vec2(1.000, 9.8));
}

// The vertices have the number of the ring, and of the side of 16. For each part: one end and the height of the railing,
// the other end (or the direction of the railing for posts) and the shape, and the light.
void main()
{
	int ring = int(a_position.x + 0.5);
	float side = a_position.y;
	float shape = i_data1.w;
	float angle = side * 6.283185 / 16.0;
	float scale = i_data0.w / 102.0;
	vec2 around = vec2(cos(angle), sin(angle));
	vec3 from = i_data0.xyz;
	vec3 to = i_data1.xyz;
	vec3 world;
	vec3 n;
	vec2 uv;
	float dark = 1.0;

	if (shape < 0.5)
	{
		vec2 at = profile(ring);
		vec2 before = profile(ring > 0 ? ring - 1 : 0);
		vec2 after = profile(ring < 18 ? ring + 1 : 18);
		vec3 across = vec3(-to.z, 0.0, to.x);
		vec3 outwards = to * around.x + across * around.y;
		world = from + outwards * at.y * scale + vec3(0.0, at.x * 90.0 * scale, 0.0);
		vec2 along = vec2((after.x - before.x) * 90.0, after.y - before.y);
		n = normalize(outwards * along.x - vec3(0.0, along.y, 0.0));
		dark = 0.62 + 0.38 * smoothstep(3.0, 9.0, at.y);
		uv = vec2(dot(world, to) + dot(world, across), world.y) / 170.0 + vec2_splat(fract(dot(from, vec3(0.137, 0.0, 0.219))));
	}
	else
	{
		bool curb = shape > 1.5;
		vec3 dir = normalize(to - from);
		vec3 across = normalize(cross(vec3(0.0, 1.0, 0.0), dir));
		vec3 up = cross(dir, across);
		vec2 half_size = (curb ? vec2(11.5, 3.2) : vec2(12.5, 7.6)) * scale;
		vec2 bent = sign(around) * pow(max(abs(around), vec2_splat(1e-5)), vec2_splat(curb ? 0.35 : 0.62));
		bool cap = ring == 0 || ring == 5;
		vec3 middle = (ring < 3 ? from - dir * 4.0 * scale : to + dir * 4.0 * scale) + up * (curb ? 2.0 : 94.4) * scale;
		world = middle + (cap ? 0.0 : 1.0) * (across * bent.x * half_size.x + up * bent.y * half_size.y);
		n = ring < 2 ? -dir : ring > 3 ? dir : normalize(across * bent.x / half_size.x + up * bent.y / half_size.y);
		uv = curb ? vec2(dot(world, dir), dot(world, across) + world.y) / 170.0 : vec2(side / 16.0 * 0.42, dot(world, dir) / 330.0);
	}
	v_world = vec4(world, dark);
	v_direction = vec4(n, 0.0);
	v_leaf = vec4(uv, shape, 0.0);
	v_light = i_data2;
	gl_Position = to_clip(world);
}
