$input v_tex

#include <bgfx_shader.sh>
#include "scene.sh"

SAMPLER2DMS(s_tex0, 0);
SAMPLER2DMS(s_tex1, 1);

// The same as fs_resolve.sc when there are several samples for each pixel
void main()
{
	ivec2 pixel = ivec2(gl_FragCoord.xy);
	int count = int(SAMPLES + 0.5);
	vec4 sum = vec4_splat(0.0);
	for (int i = 0; i < count; i++)
	{
		sum += texelFetch(s_tex0, pixel, i);
	}
	gl_FragData[0] = sum / SAMPLES;
	gl_FragData[1] = vec4(texelFetch(s_tex1, pixel, 0).r, 0.0, 0.0, 1.0);
}
