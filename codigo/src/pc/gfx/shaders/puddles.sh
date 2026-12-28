// Where rain collects. Needs noise.sh

uniform vec4 u_pools[15]; // CASTLE_POOLS in graphics_options.h: x, z and radius

// Seen from above: 0 to 1. Must match puddles.c, like the two functions after it.
float hollows(vec2 p, float chosen)
{
	float deepest = 0.0;
	BRANCH
	if (chosen > 0.5)
	{
		float uneven = 0.11 * (noise3(vec3(p.x / 150.0, 11.0, p.y / 150.0)) - 0.5);
		LOOP
		for (int i = 0; i < 15; i++)
		{
			deepest = max(deepest, 0.95 - 0.30 * length(p - u_pools[i].xy) / max(u_pools[i].z, 1.0) + uneven);
		}
	}
	else
	{
		deepest = 0.62 * noise3(vec3(p.x / 460.0, 3.0, p.y / 460.0)) + 0.28 * noise3(vec3(p.x / 190.0, 11.0, p.y / 190.0)) + 0.10 * noise3(vec3(p.x / 70.0, 19.0, p.y / 70.0));
	}
	return deepest;
}
float pool_at(float hollow, float up, float puddles, float blur)
{
	float edge = 1.06 - 0.40 * puddles;
	return puddles <= 0.0 ? 0.0 : smoothstep(edge - 0.006 - blur, edge + 0.006 + blur, hollow) * smoothstep(0.952, 0.972, up) * smoothstep(0.0, 0.06, puddles);
}
float mud_at(float hollow, float up, float mud, float blur)
{
	float edge = 1.06 - 0.44 * mud;
	return mud <= 0.0 ? 0.0 : smoothstep(edge - 0.03 - blur, edge + 0.03 + blur, hollow) * smoothstep(0.905, 0.950, up) * smoothstep(0.0, 0.06, mud);
}

float hash1(vec3 p)
{
	p = fract(p * vec3(0.1031, 0.1030, 0.0973));
	p += vec3_splat(dot(p, p.yxz + vec3_splat(33.33)));
	return fract((p.x + p.y) * p.z);
}

// How raindrops tilt the water
vec2 drops(vec2 p, float time)
{
	vec2 slope = vec2_splat(0.0);
	UNROLL
	for (int layer = 0; layer < 2; layer++)
	{
		vec2 q = p / 46.0 + vec2_splat(float(layer) * 0.47);
		vec2 cell = floor(q);
		float t = time * 1.4 + hash1(vec3(cell, float(layer) * 5.0));
		float turn = floor(t);
		float age = t - turn;
		vec2 center = vec2_splat(0.3) + 0.4 * vec2(hash1(vec3(cell, turn)), hash1(vec3(cell.yx, turn + 40.0)));
		vec2 away = (q - cell - center) * 46.0;
		float r = length(away);
		float front = r - age * 15.0;
		slope += away / max(r, 0.5) * sin(front * 1.3) * exp(-front * front * 0.08) * (1.0 - age) * (hash1(vec3(cell, turn + 80.0)) < 0.5 ? 0.22 : 0.0);
	}
	return slope;
}
