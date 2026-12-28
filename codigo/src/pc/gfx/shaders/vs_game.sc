$input a_position, a_texcoord0, a_texcoord1, a_texcoord2, a_texcoord3, a_texcoord4, a_texcoord5
$output v_tex, v_fog, v_input1, v_input2, v_input3, v_input4

#include <bgfx_shader.sh>

// gfx_pc.c already transforms the vertices
void main()
{
	gl_Position = a_position;
	v_tex = a_texcoord0;
	v_fog = a_texcoord1;
	v_input1 = a_texcoord2;
	v_input2 = a_texcoord3;
	v_input3 = a_texcoord4;
	v_input4 = a_texcoord5;
}
