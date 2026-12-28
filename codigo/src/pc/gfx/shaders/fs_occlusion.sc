$input v_tex

#include "occlusion.sh"

SAMPLER2D(s_tex0, 0); // The depth
SAMPLER2D(s_tex1, 1); // Made by fs_distances.sc

vec3 place_of(ivec2 pixel)
{
	pixel = clamp(pixel, ivec2(0, 0), ivec2(PICTURE_SIZE) - ivec2(1, 1));
	return through_screen((vec2(pixel) + vec2_splat(0.5)) / PICTURE_SIZE) * distance_of(texelFetch(s_tex0, pixel, 0).r);
}

// Red: how much light is left, green: distance for the blur
void main()
{
	ivec2 pixel = ivec2(gl_FragCoord.xy) * 2;
	vec2 uv = (vec2(pixel) + vec2_splat(0.5)) / PICTURE_SIZE;
	vec3 p = place_of(pixel);
	float open_to = 1.0;
	BRANCH
	if (p.z <= FAR_Z * 0.6)
	{
		// The smaller step on each side, so edges don't get wrong normals
		vec3 l = p - place_of(pixel - ivec2(1, 0));
		vec3 r = place_of(pixel + ivec2(1, 0)) - p;
		vec3 u = p - place_of(pixel - ivec2(0, 1));
		vec3 d = place_of(pixel + ivec2(0, 1)) - p;
		vec3 n = normalize(cross(abs(l.z) < abs(r.z) ? l : r, abs(u.z) < abs(d.z) ? u : d));
		if (dot(n, p) > 0.0)
		{
			n = -n;
		}
		float angle = 6.2832 * fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));
		// What is close to the camera gets smaller shadows. Large ones would need more samples to be smooth.
		float height = 2.0 * p.z * TAN_HALF_FOV;
		float reach = min(90.0 / height, 0.08);
		float radius = reach * height;
		float sum = 0.0;
		ivec2 last = ivec2(HALF_SIZE) - ivec2(1, 1);
		LOOP
		for (int i = 0; i < 18; i++)
		{
			float a = angle + float(i) * 2.39996;
			vec2 offset = vec2(cos(a) / ASPECT, sin(a)) * reach * sqrt((float(i) + 0.5) / 18.0);
			ivec2 at = clamp(ivec2((uv + offset) * PICTURE_SIZE * 0.5), ivec2(0, 0), last);
			vec2 there = (vec2(at * 2) + vec2_splat(0.5)) / PICTURE_SIZE;
			vec3 v = through_screen(there) * texelFetch(s_tex1, at, 0).r - p;
			float len = length(v) + 0.001;
			sum += max(0.0, dot(n, v) / len - 0.12) * saturate(1.0 - len * len / (radius * radius));
		}
		open_to = saturate(1.0 - 1.7 * sum / 18.0);
	}
	gl_FragColor = vec4(open_to, p.z, 0.0, 1.0);
}
