$input v_tex

#include <bgfx_shader.sh>

SAMPLER2D(s_tex0, 0);

uniform vec4 u_blur; // From one pixel to the next, in the direction that it goes, and the size of the picture

// Half of a Gaussian blur with a sigma of 7 pixels, along x or y. Each sample is between two pixels.
void main()
{
	vec2 uv = gl_FragCoord.xy / u_blur.zw;
	vec3 sum = texture2DLod(s_tex0, uv, 0.0).rgb;
	float weights = 1.0;
	UNROLL
	for (int i = 0; i < 10; i++)
	{
		float x = 2.0 * float(i) + 1.0;
		float a = exp(-x * x / 98.0);
		float b = exp(-(x + 1.0) * (x + 1.0) / 98.0);
		vec2 off = u_blur.xy * (x + b / (a + b));
		sum += (texture2DLod(s_tex0, uv + off, 0.0).rgb + texture2DLod(s_tex0, uv - off, 0.0).rgb) * (a + b);
		weights += 2.0 * (a + b);
	}
	gl_FragColor = vec4(sum / weights, 1.0);
}
