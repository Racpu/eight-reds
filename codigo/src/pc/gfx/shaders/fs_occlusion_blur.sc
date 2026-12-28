$input v_tex

#include "occlusion.sh"

SAMPLER2D(s_tex0, 0);

// Average of the neighbors at a similar distance
void main()
{
	ivec2 center = ivec2(gl_FragCoord.xy);
	ivec2 last = ivec2(HALF_SIZE) - ivec2(1, 1);
	float z = texelFetch(s_tex0, center, 0).g;
	float sum = 0.0;
	float weights = 0.0001;
	for (int y = -2; y <= 2; y++)
	{
		for (int x = -2; x <= 2; x++)
		{
			vec2 s = texelFetch(s_tex0, clamp(center + ivec2(x, y), ivec2(0, 0), last), 0).rg;
			float w = similar(s.g, z);
			sum += s.r * w;
			weights += w;
		}
	}
	gl_FragColor = vec4(sum / weights, z, 0.0, 1.0);
}
