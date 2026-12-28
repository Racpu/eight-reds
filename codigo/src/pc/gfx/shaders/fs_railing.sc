$input v_world, v_direction, v_leaf, v_light

#include <bgfx_shader.sh>
#include "scene.sh"

SAMPLER2D(s_tex0, 0); // Wood
SAMPLER2D(s_tex1, 1); // Stone

uniform vec4 u_tints[2]; // Gloss in the last one

void main()
{
	vec3 wood = texture2D(s_tex0, v_leaf.xy).rgb * u_tints[0].rgb;
	vec3 stone = texture2D(s_tex1, v_leaf.xy).rgb * u_tints[1].rgb * 1.3; // The average of the original includes the shadows painted on it
	bool handrail = abs(v_leaf.z - 1.0) < 0.5;
	vec3 color = handrail ? wood : stone;
	float gloss = handrail ? u_tints[0].w : u_tints[1].w;
	vec3 n = normalize(v_direction.xyz);
	vec3 view = normalize(CAMERA - v_world.xyz);
	float light = 0.5 + 0.5 * dot(n, SUN);
	color *= (0.42 + 0.78 * light * light + 0.10 * saturate(-dot(n, SUN))) * v_world.w;
	float shine = 0.6 * pow(saturate(dot(n, normalize(view + SUN))), 45.0) + 0.25 * pow(1.0 - saturate(dot(n, view)), 4.0);
	color = saturate(color) * v_light.rgb;
	color += gloss * shine * (vec3_splat(1.0) - color);
	gl_FragColor = vec4(color, 1.0);
}
