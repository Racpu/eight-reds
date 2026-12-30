$input v_tex

#include <bgfx_shader.sh>

SAMPLER2D(s_tex0, 0); // The finished picture of the scene, smaller than the window

uniform vec4 u_enlarge; // The size of the picture, and that of the window

float weight_at(float r)
{
	// Cubic, from Catmull and Rom
	return r < 1.0 ? (1.5 * r - 2.5) * r * r + 1.0 : r < 2.0 ? ((2.5 - 0.5 * r) * r - 4.0) * r + 2.0 : 0.0;
}

// Enlarges without steps along edges and without blurring across them
void main()
{
	vec2 at = gl_FragCoord.xy * u_enlarge.xy / u_enlarge.zw - vec2_splat(0.5);
	ivec2 corner = ivec2(floor(at));
	ivec2 last = ivec2(u_enlarge.xy) - ivec2(1, 1);
	vec2 part = fract(at);
	vec3 c[16];
	float grey[16];
	UNROLL
	for (int i = 0; i < 16; i++)
	{
		c[i] = texelFetch(s_tex0, clamp(corner + ivec2(i % 4 - 1, i / 4 - 1), ivec2(0, 0), last), 0).rgb;
		grey[i] = dot(c[i], vec3(0.299, 0.587, 0.114));
	}
	// How the brightness changes at the four nearest ones: xx, yy and xy
	vec3 change = vec3_splat(0.0);
	vec3 low = vec3_splat(1.0);
	vec3 high = vec3_splat(0.0);
	UNROLL
	for (int j = 0; j < 4; j++)
	{
		int k = 5 + j % 2 + 4 * (j / 2);
		vec2 g = vec2(grey[k + 1] - grey[k - 1], grey[k + 4] - grey[k - 4]);
		change += vec3(g * g, g.x * g.y) * (j % 2 == 1 ? part.x : 1.0 - part.x) * (j / 2 == 1 ? part.y : 1.0 - part.y);
		low = min(low, c[k]);
		high = max(high, c[k]);
	}
	float different = 0.5 * (change.x - change.y);
	float root = sqrt(different * different + change.z * change.z);
	vec2 across = different > 0.0 ? vec2(different + root, change.z) : vec2(change.z, root - different);
	across = dot(across, across) > 1e-12 ? normalize(across) : vec2(1.0, 0.0);
	// 1 on a clean edge
	float edge = 2.0 * root / (change.x + change.y + 0.002);
	vec2 reach = vec2(1.0 + 0.12 * edge, 1.0 - 0.42 * edge);
	vec3 sum = vec3_splat(0.0);
	float weights = 0.0;
	UNROLL
	for (int m = 0; m < 16; m++)
	{
		vec2 d = vec2(float(m % 4) - 1.0, float(m / 4) - 1.0) - part;
		float w = weight_at(length(vec2(dot(d, across), dot(d, vec2(-across.y, across.x))) * reach));
		sum += c[m] * w;
		weights += w;
	}
	gl_FragColor = vec4(clamp(sum / weights, low, high), 1.0);
}
