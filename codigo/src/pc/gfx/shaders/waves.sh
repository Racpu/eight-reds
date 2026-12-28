// Noise from -1 to 1 and how it changes along x and y
float water_hash(vec2 p)
{
	vec3 q = fract(p.xyx * 0.1031);
	q += vec3_splat(dot(q, q.yzx + vec3_splat(33.33)));
	return fract((q.x + q.y) * q.z);
}
vec3 water_noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	vec2 u = f * f * f * (f * (f * 6.0 - vec2_splat(15.0)) + vec2_splat(10.0));
	vec2 du = 30.0 * f * f * (f * (f - vec2_splat(2.0)) + vec2_splat(1.0));
	float a = water_hash(i);
	float b = water_hash(i + vec2(1.0, 0.0));
	float c = water_hash(i + vec2(0.0, 1.0));
	float d = water_hash(i + vec2(1.0, 1.0));
	float k = a - b - c + d;
	return vec3(a + (b - a) * u.x + (c - a) * u.y + k * u.x * u.y, du * (vec2(b - a, c - a) + k * u.yx)) * 2.0 - vec3(1.0, 0.0, 0.0);
}
// The net of light that waves throw on the ground
float caustics(vec2 p, float time)
{
	vec2 q = p / 150.0;
	q += 0.35 * water_noise(q * 0.7 + vec2_splat(time * 0.13)).yz;
	float a = abs(water_noise(q + vec2(time * 0.21, time * 0.11)).x);
	float b = abs(water_noise(q * 1.37 + vec2(-time * 0.17, time * 0.19) + vec2_splat(5.0)).x);
	return pow(saturate(1.0 - 1.6 * min(a, b) - 0.5 * max(a, b)), 3.0);
}
