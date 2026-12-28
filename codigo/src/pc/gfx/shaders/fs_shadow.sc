$input v_map_tex, v_map

#include <bgfx_shader.sh>

SAMPLER2D(s_tex0, 0); // White for what has no holes

void main()
{
	if (texture2D(s_tex0, v_map_tex.xy).a < 0.3) discard;
	gl_FragColor = v_map;
}
