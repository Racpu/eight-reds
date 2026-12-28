$input v_tex

#include <bgfx_shader.sh>
#include "scene.sh"

SAMPLER2D(s_tex0, 0); // The scene
SAMPLER2D(s_tex1, 1); // Its depth

// What is very bright, in a quarter of the size
void main()
{
	vec2 uv = gl_FragCoord.xy / max(floor(PICTURE_SIZE * 0.25), vec2_splat(1.0));
	vec2 px = vec2_splat(1.0) / PICTURE_SIZE;
	vec3 c = texture2DLod(s_tex0, uv + px * vec2(-1.0, -1.0), 0.0).rgb + texture2DLod(s_tex0, uv + px * vec2(1.0, -1.0), 0.0).rgb
		+ texture2DLod(s_tex0, uv + px * vec2(-1.0, 1.0), 0.0).rgb + texture2DLod(s_tex0, uv + px * vec2(1.0, 1.0), 0.0).rgb;
	c *= 0.25;
	if (texelFetch(s_tex1, ivec2(uv * PICTURE_SIZE), 0).r < 1.0)
	{
		c *= DAY_LIGHT;
	}
	gl_FragColor = vec4(c * smoothstep(0.72, 1.0, max(c.r, max(c.g, c.b))), 1.0);
}
