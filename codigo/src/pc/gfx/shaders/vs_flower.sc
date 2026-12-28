$input a_position, i_data0, i_data1
$output v_plain

#include "plants.sh"

// A stem with two leaves (10 vertices) and a flower with five petals around its heart (22)
void main()
{
	int k = int(a_position.x + 0.5);
	Tuft t = unpacked(i_data0, i_data1);
	float seed = t.random * 7.0 + 0.77;
	float r0 = number(seed);
	float r1 = number(seed + 3.1);
	float r2 = number(seed + 5.7);
	float r3 = number(seed + 8.3);
	vec3 p = t.position;
	float away = length(p - CAMERA);
	float kept = kept_at(away);
	float grown = saturate((kept - t.rank) / (0.25 * kept + 0.0001));
	vec3 up = vec3(t.lean.x, sqrt(max(1.0 - dot(t.lean, t.lean), 0.0)), t.lean.y);
	vec3 pound = pounded(p);
	vec2 push = mix(t.push, pound.xy * 0.95, pound.z);
	grown *= outside_mud(before_turn(p), up);

	// Mostly small yellow ones, with larger pink and white ones between them, like in the original image
	bool large = r0 > 0.84;
	vec3 petals = mix(vec3(0.98, 0.36, 0.55), vec3(1.0, 0.6, 0.78), r2);
	vec3 heart = vec3(1.0, 0.82, 0.2);
	if (!large)
	{
		petals = mix(vec3(1.0, 0.72, 0.05), vec3(1.0, 0.9, 0.16), r2);
		heart = vec3(0.93, 0.5, 0.04);
	}
	else if (r0 > 0.955)
	{
		petals = vec3(1.0, 0.93, 0.97);
	}
	if (MEADOW > 0.0)
	{
		// Each part of a meadow has more of one color
		float which = noise3(vec3(p.x / 340.0, 5.0, p.z / 340.0)) + 0.34 * (r0 - 0.5);
		large = r2 > 0.62;
		heart = vec3(1.0, 0.80, 0.14);
		if (which < 0.40)
		{
			petals = mix(vec3(1.0, 0.95, 0.93), vec3(1.0, 0.84, 0.90), r3);
		}
		else if (which < 0.52)
		{
			petals = mix(vec3(0.98, 0.34, 0.54), vec3(1.0, 0.56, 0.74), r3);
		}
		else if (which < 0.62)
		{
			petals = mix(vec3(1.0, 0.74, 0.04), vec3(1.0, 0.90, 0.16), r3);
			heart = vec3(0.93, 0.5, 0.04);
		}
		else
		{
			petals = mix(vec3(0.56, 0.36, 0.95), vec3(0.72, 0.52, 1.0), r3);
		}
	}
	float size = (large ? 10.0 + 3.0 * r1 : 6.2 + 2.2 * r1) * grown * min(1.0 / sqrt(max(kept, 0.02)), 2.2);
	float height = (large ? 22.0 + 9.0 * r3 : 16.0 + 9.0 * r3) * grown * (1.0 - 0.55 * saturate(length(push)));
	height *= 1.0 + 0.15 * MEADOW;
	// Not all at the same time
	float closed = 1.0 - smoothstep(0.0, 1.0, saturate(OPEN * 1.6 - 0.6 * r1));
	float hangs = smoothstep(0.0, 1.0, saturate(DROOP * 1.5 - 0.5 * r0));

	float gust = gust_at(p.xz);
	float angle = r1 * 6.2832;
	vec2 aside = vec2(cos(angle), sin(angle));
	vec2 bend = aside * 0.22;
	bend += WIND_DIRECTION * WIND * (0.8 * smoothstep(0.25, 0.8, gust) + 0.14 * sin(2.5 * TIME_NOW + 4.0 * BLOWN + r2 * 6.2832));
	bend += push * 2.0 + aside * hangs * (0.25 + 0.35 * r2);
	vec3 stem = normalize(up + along_ground(bend, up));
	vec3 to_camera = normalize(CAMERA - p);
	vec3 across = normalize(cross(to_camera, stem));
	float thick = max(0.45, 0.5 * PIXEL * away);

	vec3 at;
	vec3 color;
	if (k < 4)
	{
		at = p + stem * height * float(k / 2) + across * (k == 0 || k == 2 ? -thick : thick);
		color = vec3(0.16, 0.42, 0.06) * (k < 2 ? 0.6 : 1.0);
	}
	else if (k < 10)
	{
		int leaf = (k - 4) / 3;
		int corner = k - 4 - 3 * leaf;
		float a = angle + (leaf == 0 ? 0.6 : 3.6);
		vec3 outwards = vec3(cos(a), 0.0, sin(a));
		at = p + stem * height * 0.12;
		at += corner == 2 ? outwards * height * 0.55 + up * height * 0.42 : (corner == 0 ? -1.0 : 1.0) * vec3(-outwards.z, 0.0, outwards.x) * height * 0.11;
		color = vec3(0.2, 0.52, 0.07) * (corner == 2 ? 1.15 : 0.65);
	}
	else
	{
		// Open to the sky, and a little to one side
		vec3 axis = normalize(stem * (1.0 - 1.25 * hangs) + (0.35 * (1.0 - closed) + 0.75 * hangs) * vec3(aside.x, 0.0, aside.y));
		vec3 x = normalize(cross(axis, vec3(0.0, 0.0, 1.0)));
		vec3 y = cross(x, axis);
		vec3 middle = p + stem * height;
		if (k < 26)
		{
			// The hollow between two petals, then the two corners of the end of a petal, and so on around the middle
			int i = k - 10;
			int part = i == 15 ? 3 : i - 3 * (i / 3);
			float a = angle + (float(i / 3) + (part == 1 ? 0.27 : part == 2 ? 0.73 : 0.0)) * 1.256637;
			// Closed, the petals stand up around the heart and show their backs
			float r = part == 3 ? 0.0 : part == 0 ? 0.40 * (1.0 - 0.3 * closed) : mix(0.97, 0.17, closed);
			float along = part == 3 ? 0.0 : part == 0 ? 0.42 * closed : mix(0.16, 1.10, closed);
			at = middle + (x * cos(a) + y * sin(a)) * size * r + axis * size * along;
			color = petals * (part == 3 ? 0.7 : part == 0 ? 0.78 : part == 1 ? 1.08 : 1.0);
			vec3 back = petals * (part == 1 ? 0.90 : 0.82);
			if (part == 3)
			{
				back = vec3(0.20, 0.46, 0.08);
			}
			else if (part == 0)
			{
				back = mix(petals * 0.66, vec3(0.24, 0.50, 0.10), 0.45);
			}
			color = mix(color, back, closed);
		}
		else
		{
			int i = k - 26;
			float a = float(i) * 1.04720;
			at = middle + (x * cos(a) + y * sin(a)) * size * 0.3 * (1.0 - 0.7 * closed) + axis * size * mix(0.13, 0.2, closed);
			color = heart * (i == 0 || i == 2 || i == 4 ? 0.92 : 1.08);
		}
	}
	gl_Position = to_clip(at);
	color = saturate(color * (0.9 + 0.2 * r2) * (1.0 - 0.16 * RAIN) * t.shade.rgb);
	v_plain = mix(color, FOG, t.shade.a);
}
