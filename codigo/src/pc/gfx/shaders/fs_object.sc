$input v_tex, v_fog, v_input1, v_input2, v_input3, v_input4, v_surface, v_smooth, v_edges

#include "objects.sh"

void main()
{
	vec4 texel = mixed_inputs(filtered(s_tex0, v_tex, dFdx(v_tex), dFdy(v_tex)), filtered(s_tex1, v_tex, dFdx(v_tex), dFdy(v_tex)), v_input1, v_input2, v_input3, v_input4);
	vec3 own = v_edges.xyz;
	vec3 dx = dFdx(own);
	vec3 dy = dFdy(own);
	vec3 n = v_smooth.xyz;
	bool has_normal = dot(n, n) >= 0.01;
	n = has_normal ? normalize(n) : vec3(0.0, 1.0, 0.0);
	if (KIND > 0.5 && KIND < 1.5)
	{
		texel.rgb = polished(texel.rgb, v_surface.xyz, n, has_normal);
	}
	else if (has_normal)
	{
		BRANCH
		if (KIND < 0.5)
		{
			texel.rgb = weathered(texel.rgb, v_surface.xyz, n, own);
		}
		else if (KIND < 2.5)
		{
			texel.rgb = painted(saturate(texel.rgb), v_surface.xyz, n, own, dx, dy);
		}
		else if (KIND < 3.5)
		{
			texel.rgb = chrome_cap(saturate(texel.rgb), v_surface.xyz, n, own);
		}
		else
		{
			texel.rgb = vanish_cap(saturate(texel.rgb), v_surface.xyz, n, own);
		}
	}
	gl_FragColor = with_fog(texel, v_fog, gl_FragCoord.xy);
}
