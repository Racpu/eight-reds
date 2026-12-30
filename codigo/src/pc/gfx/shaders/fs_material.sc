$input v_tex, v_fog, v_input1, v_input2, v_input3, v_input4, v_surface, v_smooth, v_edges, v_flat0, v_flat1, v_flat2, v_flat3, v_flat4, v_flat5, v_flat6

#include "material.sh"

void main()
{
	vec4 tex0 = filtered(s_tex0, v_tex, dFdx(v_tex), dFdy(v_tex));
	Surface made = surface_at(tex0, v_tex, v_surface, v_smooth.xyz, v_edges, v_flat0, v_flat1, v_flat2, v_flat3, v_flat4, v_flat5, v_flat6);
	gl_FragColor = combined(vec4(made.color, tex0.a), filtered(s_tex1, v_tex, dFdx(v_tex), dFdy(v_tex)), made.shine, v_fog, v_input1, v_input2, v_input3, v_input4, gl_FragCoord.xy);
}
