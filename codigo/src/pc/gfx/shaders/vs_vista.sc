$input a_position, a_normal, i_data0, i_data1, i_data2, i_data3
$output v_world, v_direction, v_facing, v_leaf, v_light

#include <bgfx_shader.sh>
#include "scene.sh"

// True 3D "World Beyond" vertex shader: renders distant Mushroom Kingdom hills, Toad Houses,
// castle watchtowers, floating sky islands, desert pyramids, hot-air balloons, and sky airships
// in real 3D perspective with genuine parallax and depth sorting.
void main()
{
	vec3 pos = i_data0.xyz;
	float scale_xz = i_data0.w;
	float scale_y = i_data1.x;
	float yaw = i_data1.y;
	float bob_amp = i_data1.z;
	float bob_phase = i_data1.w;

	float cy = cos(yaw);
	float sy = sin(yaw);
	vec3 lp = a_position.xyz;
	vec3 ln = a_normal.xyz;

	vec3 scaled = vec3(lp.x * scale_xz, lp.y * scale_y, lp.z * scale_xz);
	vec3 rot_p = vec3(scaled.x * cy + scaled.z * sy, scaled.y, -scaled.x * sy + scaled.z * cy);
	vec3 inv_n = vec3(ln.x / max(scale_xz, 1.0), ln.y / max(scale_y, 1.0), ln.z / max(scale_xz, 1.0));
	vec3 rot_n = normalize(vec3(inv_n.x * cy + inv_n.z * sy, inv_n.y, -inv_n.x * sy + inv_n.z * cy) + vec3(0.0, 1e-5, 0.0));

	float bob = bob_amp * sin(TIME_NOW * 0.72 + bob_phase);
	vec3 world = pos + rot_p + vec3(0.0, bob, 0.0);

	// Dedicated far-distance 3D perspective projection (near=250, far=95000) so distant
	// landmarks never clip and sort cleanly against each other before the playable level draws.
	vec3 v = seen(world - CAMERA);
	float v_near = 250.0;
	float v_far = 95000.0;
	float z = v_far * (v.z - v_near) / (v_far - v_near);
	gl_Position = vec4(v.x / (TAN_HALF_FOV * ASPECT), v.y / TAN_HALF_FOV, HOMOGENEOUS > 0.5 ? 2.0 * z - v.z : z, v.z);

	v_world = vec4(world, a_position.w);
	v_direction = vec4(lp, length(world - CAMERA));
	v_facing = vec4(rot_n, i_data2.w);
	v_leaf = vec4(i_data2.rgb, i_data3.w);
	v_light = vec4(i_data3.rgb, bob);
}
