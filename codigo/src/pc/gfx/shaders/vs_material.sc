$input a_position, a_texcoord0, a_texcoord1, a_texcoord2, a_texcoord3, a_texcoord4, a_texcoord5, a_texcoord6, a_texcoord7, a_normal, a_tangent, a_bitangent, a_color0, a_color1, a_color2, a_color3, a_weight
$output v_tex, v_fog, v_input1, v_input2, v_input3, v_input4, v_surface, v_smooth, v_edges, v_flat0, v_flat1, v_flat2, v_flat3, v_flat4, v_flat5, v_flat6

#include <bgfx_shader.sh>

// Like vs_game.sc, and what gfx_pc.c knows about the surface: struct MaterialVertex in gfx_bgfx.c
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
	v_flat0 = a_tangent;
	v_flat1 = a_bitangent;
	v_flat2 = a_color0;
	v_flat3 = a_color1;
	v_flat4 = a_color2;
	v_flat5 = a_color3;
	v_flat6 = a_weight;
}
