$input v_tex

#include <bgfx_shader.sh>

SAMPLER2D(s_tex0, 0);

// A small copy of the depth, to look for reflections quickly
void main()
{
	gl_FragColor = vec4(texelFetch(s_tex0, ivec2(gl_FragCoord.xy * 4.0), 0).r, 0.0, 0.0, 1.0);
}
