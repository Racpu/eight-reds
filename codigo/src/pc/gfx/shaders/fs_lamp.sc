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
	int kind = int(v_lamp2.z + 0.5);
	if (kind == 1)
	{
		// Night firefly
		float r = length(v_at.xy);
		float glow = 0.38 * pow(saturate(1.0 - r), 3.0) + 1.0 - smoothstep(0.06, 0.17, r);
		light = vec3(0.80, 1.0, 0.30) * glow * smoothstep(-6.0, 14.0, z - v_at.z);
	}
	else if (kind == 2 && raw < 1.0)
	{
		// Real colored directional-aware point light (paintings, stars, coins, Amps) illuminating floors, walls & Mario
		vec3 world = from_view(through_screen((vec2(pixel) + vec2_splat(0.5)) / PICTURE_SIZE) * z);
		vec3 to_l = v_lamp0.xyz - world;
		float away = length(to_l);
		float close = saturate(1.0 - away / max(v_lamp0.w, 1.0));
		float falloff = close * close * (0.62 + 0.38 * close);
		vec3 gn = normalize(cross(dFdx(world), dFdy(world)) + vec3(0.0, 1e-6, 0.0));
		if (dot(gn, CAMERA - world) < 0.0)
		{
			gn = -gn;
		}
		float ndl = 0.52 + 0.48 * saturate(dot(gn, to_l / max(away, 1.0)));
		vec3 c = texelFetch(s_tex0, pixel, 0).rgb;
		vec3 tint = v_lamp1.xyz;
		light = (c * 0.88 + vec3_splat(0.055)) * tint * falloff * ndl * 0.78;
	}
	else if (kind == 3)
	{
		// Delicate daytime butterfly fluttering over sunny lawns
		float vis = smoothstep(-4.0, 10.0, z - v_at.z);
		float roll = v_lamp2.x;
		float cr = cos(roll), sr = sin(roll);
		vec2 p = vec2(v_at.x * cr - v_at.y * sr, v_at.x * sr + v_at.y * cr);
		float flap = 0.32 + 0.68 * abs(sin(v_lamp1.w));
		vec2 q = vec2(abs(p.x) / max(flap, 0.2), p.y);
		// Upper & lower butterfly wing lobes
		float upper = 1.0 - smoothstep(0.32, 0.44, length((q - vec2(0.42, 0.24)) * vec2(1.0, 1.15)));
		float lower = 1.0 - smoothstep(0.24, 0.35, length((q - vec2(0.30, -0.26)) * vec2(1.15, 1.0)));
		float wing = saturate(upper + lower);
		vec3 tint = mix(v_lamp1.xyz, vec3(1.0, 0.98, 0.90), 0.30 * (1.0 - abs(p.x)));
		light = tint * wing * vis * 0.85;
	}
	else if (kind == 4)
	{
		// Distant gliding coastal seagull high in the open sky
		if (raw >= 0.9999)
		{
			float flap = sin(v_lamp1.w) * 0.16;
			float ax = abs(v_at.x);
			float arch = (ax < 0.88) ? (sin(ax * 3.55) * 0.22 - ax * ax * 0.18 + flap * ax) : -10.0;
			float thickness = mix(0.065, 0.020, saturate(ax));
			float gull = (1.0 - smoothstep(thickness * 0.4, thickness, abs(v_at.y - arch))) * (1.0 - smoothstep(0.75, 0.92, ax));
			light = v_lamp1.xyz * gull * 0.55;
		}
	}
	else if (kind == 5)
	{
		// Drifting sunlit golden dust mote floating inside Peach's Castle skylight & stained glass beams
		float r = length(v_at.xy);
		float soft = 0.42 * pow(saturate(1.0 - r), 2.4) + (1.0 - smoothstep(0.08, 0.24, r));
		float vis = smoothstep(-6.0, 16.0, z - v_at.z);
		light = v_lamp1.xyz * soft * vis * 0.85;
	}
	else if (kind == 0 && raw < 1.0)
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
