$input a_position, a_texcoord0, a_texcoord1, a_texcoord2, a_texcoord6, a_tangent, a_bitangent
$output v_tex, v_fog, v_input1, v_place, v_side, v_camera

#include <bgfx_shader.sh>

// The same vertices as in vs_material.sc
void main()
{
	gl_Position = a_position;
	v_tex = a_texcoord0;
	v_fog = a_texcoord1;
	v_input1 = a_texcoord2;
	v_place = a_texcoord6.xyz;
	v_side = a_tangent.xyz;
	v_camera = vec3(a_tangent.w, a_bitangent.xy);
}
