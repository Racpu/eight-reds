// Smooth noise in space, from 0 to 1

// Four hashes at once: of the corners of a cube with the same z
vec4 hash4(vec4 x, vec4 y, float z)
{
	x = fract(x * 0.1031);
	y = fract(y * 0.1030);
	z = fract(z * 0.0973);
	vec4 mixed = x * (y + vec4_splat(33.33)) + y * (x + vec4_splat(33.33)) + vec4_splat(z * (z + 33.33));
	return fract((x + y + 2.0 * mixed) * (vec4_splat(z) + mixed));
}
float noise3(vec3 p)
{
	vec3 i = floor(p);
	vec3 f = p - i;
	f = f * f * (vec3_splat(3.0) - 2.0 * f);
	vec4 x = i.xxxx + vec4(0.0, 1.0, 0.0, 1.0);
	vec4 y = i.yyyy + vec4(0.0, 0.0, 1.0, 1.0);
	vec4 c = mix(hash4(x, y, i.z), hash4(x, y, i.z + 1.0), f.z);
	vec2 e = mix(c.xz, c.yw, f.x);
	return mix(e.x, e.y, f.y);
}
