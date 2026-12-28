$input a_position, a_texcoord0, a_texcoord1, a_texcoord2, a_texcoord3, a_texcoord4, a_texcoord5, a_texcoord6, a_texcoord7, a_normal
$output v_tex, v_fog, v_input1, v_input2, v_input3, v_input4, v_surface, v_smooth, v_edges

#include <bgfx_shader.sh>

// Like vs_game.sc, and the place and normal in the world, and the place on this part: struct ObjectVertex in gfx_bgfx.c
void main()
{
	gl_Position = a_position;
	v_tex = a_texcoord0;
	v_fog = a_texcoord1;
	v_input1 = a_texcoord2;
	v_input2 = a_texcoord3;
	v_input3 = a_texcoord4;
	v_input4 = a_texcoord5;
	v_surface = a_texcoord6;
	v_smooth = a_texcoord7;
	v_edges = a_normal;
}
