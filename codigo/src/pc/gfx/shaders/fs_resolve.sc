$input v_tex

#include <bgfx_shader.sh>

SAMPLER2D(s_tex0, 0);
SAMPLER2D(s_tex1, 1);

// Copies the colors and the depth of the scene
void main()
{
	ivec2 pixel = ivec2(gl_FragCoord.xy);
	gl_FragData[0] = texelFetch(s_tex0, pixel, 0);
	gl_FragData[1] = vec4(texelFetch(s_tex1, pixel, 0).r, 0.0, 0.0, 1.0);
}
