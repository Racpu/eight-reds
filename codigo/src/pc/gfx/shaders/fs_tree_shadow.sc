$input v_map_tex, v_map

#include <bgfx_shader.sh>

SAMPLER2DARRAY(s_leaves, 0);

void main()
{
	int part = int(v_map_tex.z + 0.5);
	float shape = texture2DArray(s_leaves, vec3(v_map_tex.xy, float(clamp(part - 1, 0, 2)))).a;
	if (part > 0 && part < 4 && shape < 0.4) discard;
	gl_FragColor = v_map;
}
