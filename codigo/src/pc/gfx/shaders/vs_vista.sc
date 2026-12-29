$input a_position, a_normal, i_data0, i_data1, i_data2, i_data3
$output v_world, v_direction, v_facing, v_leaf, v_light

#include <bgfx_shader.sh>
#include "scene.sh"

// True 3D "World Beyond" vertex shader: sculpted Mushroom Kingdom alpine peaks,
// rolling foothills, grounded Toad Town cottages with drifting chimney smoke,
// castle watchtowers, drifting hot-air balloons & (in sky levels) craggy islands and airships.
void main()
{
	vec3 pos = i_data0.xyz;
	float scale_xz = i_data0.w;
	float scale_y = i_data1.x;
	float yaw = i_data1.y;
	float bob_amp = i_data1.z;
	float bob_phase = i_data1.w;
	float part = a_position.w;
	float kind = i_data2.w;

	float cy = cos(yaw);
	float sy = sin(yaw);
	vec3 lp = a_position.xyz;
	vec3 ln = a_normal.xyz;

	// Gentle living micro-motion for Toad House chimney smoke puffs (kind == 1, part == 5)
	if (kind > 0.5 && kind < 1.5 && part > 4.5 && part < 5.5)
	{
		float rise = max(lp.y - 1.38, 0.0);
		float phase = TIME_NOW * 1.15 + i_data3.w * 1.7 + rise * 4.5;
		lp.x += sin(phase) * 0.045 * rise + WIND * 0.06 * rise;
		lp.z += cos(phase * 0.83) * 0.035 * rise;
		lp.y += sin(TIME_NOW * 0.85 + i_data3.w) * 0.03 * rise;
	}
	// Subtle breeze flutter on watchtower pennant flags (kind == 2, part == 2, top finial)
	else if (kind > 1.5 && kind < 2.5 && part > 1.5 && part < 2.5 && lp.y > 2.24)
	{
		lp.z += sin(TIME_NOW * 3.6 + lp.x * 14.0 + pos.x * 0.001) * 0.025 * max(lp.x, 0.0);
	}
	// Gentle natural wind drift on the falling lower spray of translucent waterfalls (kind == 8)
	else if (kind > 7.5 && kind < 8.5)
	{
		float fall = saturate((0.14 - lp.y) / 2.55);
		float sway = fall * fall * (0.08 + 0.14 * WIND);
		lp.x += sin(TIME_NOW * 1.45 + lp.y * 2.2 + bob_phase) * sway;
		lp.z += cos(TIME_NOW * 1.10 + lp.y * 1.8 + bob_phase) * sway * 0.55;
	}

	vec3 scaled = vec3(lp.x * scale_xz, lp.y * scale_y, lp.z * scale_xz);
	vec3 rot_p = vec3(scaled.x * cy + scaled.z * sy, scaled.y, -scaled.x * sy + scaled.z * cy);
	vec3 inv_n = vec3(ln.x / max(scale_xz, 1.0), ln.y / max(scale_y, 1.0), ln.z / max(scale_xz, 1.0));
	vec3 rot_n = normalize(vec3(inv_n.x * cy + inv_n.z * sy, inv_n.y, -inv_n.x * sy + inv_n.z * cy) + vec3(0.0, 1e-5, 0.0));

	float bob = bob_amp * sin(TIME_NOW * 0.65 + bob_phase);
	vec3 world = pos + rot_p + vec3(0.0, bob, 0.0);

	// Gentle living 3D ocean swells on VISTA_MESH_SEA (kind == 11), tapering smoothly to 0 at the far horizon
	if (kind > 10.5 && kind < 11.5)
	{
		float r_sea = length(lp.xz);
		float swell_env = smoothstep(0.02, 0.14, r_sea) * (1.0 - smoothstep(0.55, 0.94, r_sea));
		float w_amp = (48.0 + 75.0 * WIND) * swell_env;
		float s1 = sin(world.x * 0.00055 + world.z * 0.00038 - TIME_NOW * 1.35);
		float s2 = cos(world.x * 0.00042 - world.z * 0.00062 - TIME_NOW * 1.05);
		world.y += (s1 * 0.62 + s2 * 0.38) * w_amp;
	}

	// Dedicated far-distance 3D perspective projection (near=250, far=115000) so distant
	// alpine ranges never clip and sort cleanly before the playable SM64 level renders.
	vec3 v = seen(world - CAMERA);
	float v_near = 250.0;
	float v_far = 115000.0;
	float z = v_far * (v.z - v_near) / (v_far - v_near);
	gl_Position = vec4(v.x / (TAN_HALF_FOV * ASPECT), v.y / TAN_HALF_FOV, HOMOGENEOUS > 0.5 ? 2.0 * z - v.z : z, v.z);

	v_world = vec4(world, part);
	v_direction = vec4(lp, length(world - CAMERA));
	v_facing = vec4(rot_n, kind);
	v_leaf = vec4(i_data2.rgb, i_data3.w);
	v_light = vec4(i_data3.rgb, v.y / (max(v.z, 1.0) * TAN_HALF_FOV));
}
