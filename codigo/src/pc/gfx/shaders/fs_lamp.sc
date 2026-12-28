$input v_at, v_lamp0, v_lamp1, v_lamp2

#include <bgfx_shader.sh>
#include "scene.sh"

SAMPLER2D(s_tex0, 0); // The scene
SAMPLER2D(s_tex1, 1); // Its depth

// Added to the finished picture, because the night has darkened the scene by then
void main()
{
	ivec2 pixel = ivec2(gl_FragCoord.xy);
	float raw = texelFetch(s_tex1, pixel, 0).r;
	float z = distance_of(raw);
	vec3 light = vec3_splat(0.0);
	if (v_lamp2.z > 0.5)
	{
		float r = length(v_at.xy);
		float glow = 0.38 * pow(saturate(1.0 - r), 3.0) + 1.0 - smoothstep(0.06, 0.17, r);
		light = vec3(0.80, 1.0, 0.30) * glow * smoothstep(-6.0, 14.0, z - v_at.z);
	}
	else if (raw < 1.0)
	{
		vec3 p = from_view(through_screen((vec2(pixel) + vec2_splat(0.5)) / PICTURE_SIZE) * z) - v_lamp0.xyz;
		vec3 facing = v_lamp1.xyz;
		float half_width = v_lamp1.w;
		float half_height = v_lamp2.x;
		vec3 c = texelFetch(s_tex0, pixel, 0).rgb;
		float across = dot(p, vec3(facing.z, 0.0, -facing.x));
		float before = dot(p, facing);
		vec3 warm = vec3(1.0, 0.66, 0.26);
		// The window itself
		float inside = (1.0 - smoothstep(0.86, 1.02, length(vec2(across / half_width, p.y / half_height)))) * (1.0 - smoothstep(20.0, 40.0, abs(before)));
		bool princess = half_width > 300.0;
		light = inside * (princess ? c * vec3(0.85, 0.66, 0.42) + 0.10 * warm : (c * 1.25 + vec3_splat(0.28)) * warm);
		// And what is around it
		float away = length(vec3(max(abs(across) - half_width * 0.7, 0.0), max(abs(p.y) - half_height * 0.7, 0.0), before));
		float close = saturate(1.0 - away / (v_lamp0.w * 0.85));
		light += c * warm * 0.75 * close * close * smoothstep(-60.0, -10.0, before) * (1.0 - inside);
	}
	gl_FragColor = vec4(light * v_lamp2.y, 0.0);
}
