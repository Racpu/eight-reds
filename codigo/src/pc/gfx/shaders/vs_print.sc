$input a_position, i_data0, i_data1, i_data2, i_data3
$output v_flat0, v_flat1, v_flat2, v_flat3

// A box around a footprint, so that it follows the ground: the same as print_vertex in gfx_metal.m

#include <bgfx_shader.sh>
#include "prints.sh"

void main()
{
	vec3 normal = i_data2.xyz;
	vec3 right = cross(normal, i_data1.xyz);
	vec2 size = print_size(i_data2.w, i_data1.w);
	vec3 p = i_data0.xyz + right * a_position.x * size.x + i_data1.xyz * a_position.y * size.y
		+ normal * (a_position.z > 0.0 ? 26.0 : -14.0) * (i_data2.w > 7.5 ? 1.6 : 1.0);
	vec3 at = seen(p - CAMERA);
	gl_Position = vec4(at.x / (TAN_HALF_FOV * ASPECT), at.y / TAN_HALF_FOV, at.z * 0.5, at.z);
	v_flat0 = i_data0;
	v_flat1 = i_data1;
	v_flat2 = i_data2;
	v_flat3 = i_data3;
}
