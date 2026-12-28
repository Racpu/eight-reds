$input v_tex

#include <bgfx_shader.sh>

SAMPLER2D(s_tex0, 0); // The depth without the object, and with it
SAMPLER2D(s_tex1, 1);

uniform vec4 u_fade;

// Moves the surface back to what is behind it, so that its shading by the effects also disappears bit by bit
void main()
{
	ivec2 pixel = ivec2(gl_FragCoord.xy);
	float b = texelFetch(s_tex0, pixel, 0).r;
	float w = texelFetch(s_tex1, pixel, 0).r;
	if (b == w)
	{
		discard;
	}
	gl_FragColor = vec4_splat(0.0);
	gl_FragDepth = mix(b, w, u_fade.x);
}
