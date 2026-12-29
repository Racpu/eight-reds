$input v_part, v_part_color, v_shape

#include <bgfx_shader.sh>
#include "scene.sh"
#include "waves.sh"
#include "particles.sh"

float puff_noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	f = f * f * (vec2_splat(3.0) - 2.0 * f);
	return mix(mix(water_hash(i), water_hash(i + vec2(1.0, 0.0)), f.x), mix(water_hash(i + vec2(0.0, 1.0)), water_hash(i + vec2(1.0, 1.0)), f.x), f.y);
}

// The result is multiplied by its alpha, so that what glows can add light instead of covering what is behind it
void main()
{
	vec2 uv = v_part.xy;
	vec2 extra = v_part.zw;
	vec3 color = v_part_color.rgb;
	float alpha = v_part_color.a;
	float glow = 0.0;
	float d = length(uv);
	int shape = int(v_shape.x + 0.5);
	if (shape == int(SHAPE_STREAK))
	{
		alpha *= (1.0 - uv.y * uv.y) * falls(0.35, 1.0, abs(uv.x));
	}
	else if (shape == int(SHAPE_DOT))
	{
		alpha *= falls(0.35, 1.0, d);
	}
	else if (shape == int(SHAPE_FLAKE))
	{
		// Delicate 6-pointed crystalline snowflake with soft powdery halo (never uniform flat blobs)
		float angle = atan2(uv.y, uv.x) + extra.x * 6.2832;
		float arm = pow(0.5 + 0.5 * cos(angle * 6.0), 2.2);
		float branch = 0.5 + 0.5 * cos(angle * 12.0 + d * 8.0);
		float edge = 0.62 + 0.28 * arm + 0.08 * branch * smoothstep(0.25, 0.75, d);
		float crystal = falls(edge * 0.22, edge, d);
		float halo = falls(0.15, 0.95, d) * 0.38;
		float core = falls(0.05, 0.32, d);
		color = mix(color, vec3(1.0, 1.0, 1.0), core * 0.55);
		alpha *= saturate(crystal * 0.85 + halo);
	}
	else if (shape == int(SHAPE_CLOUD))
	{
		vec2 p = uv * 1.9 + vec2_splat(extra.x);
		float n = 0.65 * puff_noise(p + vec2_splat(extra.y)) + 0.35 * puff_noise(p * 2.3 - vec2_splat(extra.y));
		float inside = saturate(1.0 - d);
		alpha *= inside * inside * (3.0 - 2.0 * inside) * smoothstep(0.12, 0.85, n + 0.35 * inside) * 1.6;
	}
	else if (shape == int(SHAPE_WISP))
	{
		float n = puff_noise(vec2(uv.x * 2.6 - extra.y * 3.0 + extra.x, uv.y * 1.3 + extra.x)) * 0.6
			+ puff_noise(vec2(uv.x * 7.0 - extra.y * 6.0, uv.y * 2.6) + vec2_splat(extra.x)) * 0.4;
		alpha *= (1.0 - uv.y * uv.y) * falls(0.2, 1.0, abs(uv.x)) * smoothstep(0.28, 0.85, n);
	}
	else if (shape == int(SHAPE_LEAF))
	{
		float edge = 0.95 * (1.0 - uv.x * uv.x) * (1.0 - 0.35 * uv.x) - abs(uv.y);
		alpha *= smoothstep(0.0, 0.12, edge);
		color *= abs(uv.y) < 0.07 ? 1.25 : 0.94 + 0.12 * uv.y;
	}
	else if (shape == int(SHAPE_RING))
	{
		alpha *= smoothstep(0.55, 0.8, d) * falls(0.85, 1.0, d);
	}
	else if (shape == int(SHAPE_BUBBLE))
	{
		float rim = smoothstep(0.54, 0.92, d) * falls(0.93, 1.0, d);
		float shine = falls(0.08, 0.30, length(uv - vec2(-0.34, 0.38)));
		float shine2 = falls(0.10, 0.36, length(uv - vec2(0.34, -0.34))) * 0.32;
		if (extra.x > 0.5)
		{
			// Delicate rainbow thin-film soap iridescence around the rim + glossy white catchlight!
			float ang = atan2(uv.y, uv.x) + extra.y;
			vec3 irid = vec3(
				0.58 + 0.42 * cos(ang * 1.5 + 0.0),
				0.58 + 0.42 * cos(ang * 1.5 + 2.094),
				0.58 + 0.42 * cos(ang * 1.5 + 4.189)
			);
			color = mix(color, irid, 0.62 * rim);
			color = mix(color, vec3(1.0, 1.0, 1.0), saturate(shine * 0.95 + shine2 * 0.5));
			alpha *= 0.08 * falls(0.95, 1.0, d) + 0.72 * rim + 0.95 * shine + shine2;
		}
		else
		{
			alpha *= 0.10 * falls(0.95, 1.0, d) + 0.65 * rim + 0.90 * shine + shine2 * 0.5;
		}
	}
	else if (shape == int(SHAPE_HALO))
	{
		float halo = saturate(1.0 - d);
		alpha *= halo * halo;
		glow = 1.0;
	}
	else if (shape == int(SHAPE_TWINKLE))
	{
		// Four thin rays
		vec2 q = abs(uv);
		float rays = saturate(1.0 - q.x) * exp(-q.y * 22.0) + saturate(1.0 - q.y) * exp(-q.x * 22.0);
		alpha *= saturate(rays + falls(0.0, 0.30, d));
		glow = 0.9;
	}
	else
	{
		float core = falls(0.12, 0.42, d);
		float halo = saturate(1.0 - d);
		color = mix(color, vec3(1.0, 0.93, 0.72), core * 0.7);
		alpha *= core + 0.42 * halo * halo * halo;
		glow = 0.85;
	}
	if (alpha < 0.003)
	{
		discard;
	}
	gl_FragColor = vec4(color * alpha, alpha * (1.0 - glow));
}
