// The color combiner of the N64: (a - b) * c + d, apart for the color and for the alpha. What each one is comes in
// uniforms, so that a single program does all the combinations. The numbers are those of SHADER_... in gfx_cc.h
#include <bgfx_shader.sh>

SAMPLER2D(s_tex0, 0);
SAMPLER2D(s_tex1, 1);

uniform vec4 u_color;   // a, b, c, d
uniform vec4 u_alpha;   // a, b, c, d
uniform vec4 u_options; // Has alpha, fog, cut out edges, noise
uniform vec4 u_frame;   // Number of the frame, height of the viewport, most samples at an angle (0: as many as there are)

float random3(vec3 value)
{
	return fract(sin(dot(sin(value), vec3(12.9898, 78.233, 37.719))) * 143758.5453);
}

// The same as texture2DGrad, with fewer samples at an angle if the player chose that
vec4 filtered(sampler2D image, vec2 uv, vec2 dx, vec2 dy)
{
	if (u_frame.z > 0.5)
	{
		// What a pixel covers is an ellipse. When it is too long, it is made wider.
		vec2 size = vec2(textureSize(image, 0));
		vec2 a = dx * size;
		vec2 b = dy * size;
		float mean = 0.5 * (dot(a, a) + dot(b, b));
		float different = 0.5 * (a.x * a.x + b.x * b.x - a.y * a.y - b.y * b.y);
		float both = a.x * a.y + b.x * b.y;
		float root = sqrt(different * different + both * both);
		float longest = sqrt(mean + root);
		if (root > 1e-9 && longest > u_frame.z * sqrt(max(mean - root, 0.0)))
		{
			vec2 along = normalize(different > 0.0 ? vec2(different + root, both) : vec2(both, root - different));
			dx = along * longest / size;
			dy = vec2(-along.y, along.x) * longest / u_frame.z / size;
		}
	}
	return texture2DGrad(image, uv, dx, dy);
}

vec4 mixed_inputs(vec4 tex0, vec4 tex1, vec4 in1, vec4 in2, vec4 in3, vec4 in4)
{
	vec4 texel;

	vec4 items[8];
	items[0] = vec4_splat(0.0);
	items[1] = in1;
	items[2] = in2;
	items[3] = in3;
	items[4] = in4;
	items[5] = tex0;
	items[6] = tex0.aaaa;
	items[7] = tex1;

	texel.rgb = (items[int(u_color.x)].rgb - items[int(u_color.y)].rgb) * items[int(u_color.z)].rgb + items[int(u_color.w)].rgb;
	texel.a = 1.0;
	if (u_options.x > 0.5)
	{
		texel.a = (items[int(u_alpha.x)].a - items[int(u_alpha.y)].a) * items[int(u_alpha.z)].a + items[int(u_alpha.w)].a;
		if (u_options.z > 0.5)
		{
			if (texel.a <= 0.3) discard;
			texel.a = 1.0;
		}
	}
	return texel;
}

// And noise
vec4 with_fog(vec4 texel, vec4 fog, vec2 pixel)
{
	if (u_options.y > 0.5)
	{
		texel.rgb = mix(texel.rgb, fog.rgb, fog.a);
	}
	if (u_options.x > 0.5 && u_options.w > 0.5)
	{
		texel.a *= floor(random3(vec3(floor(pixel * (240.0 / u_frame.y)), u_frame.x)) + 0.5);
	}
	return texel;
}

// Shine is light that comes on top, or less than 0 for what has none
vec4 combined(vec4 tex0, vec4 tex1, vec3 shine, vec4 fog, vec4 in1, vec4 in2, vec4 in3, vec4 in4, vec2 pixel)
{
	vec4 texel = mixed_inputs(tex0, tex1, in1, in2, in3, in4);
	if (shine.x >= 0.0)
	{
		texel.rgb = saturate(texel.rgb);
		texel.rgb += shine * (vec3_splat(1.0) - texel.rgb);
	}
	return with_fog(texel, fog, pixel);
}

vec4 game_color(vec2 tex, vec4 fog, vec4 in1, vec4 in2, vec4 in3, vec4 in4, vec2 pixel)
{
	return combined(filtered(s_tex0, tex, dFdx(tex), dFdy(tex)), filtered(s_tex1, tex, dFdx(tex), dFdy(tex)), vec3_splat(-1.0), fog, in1, in2, in3, in4, pixel);
}

// The depth of what lies on another surface. Like glPolygonOffset(-2, -2), which bgfx does not have.
float decal_depth(float z)
{
	float slope = max(abs(dFdx(z)), abs(dFdy(z)));
	return clamp(z - 2.0 * slope - 2.0 / 8388608.0, 0.0, 1.0);
}
