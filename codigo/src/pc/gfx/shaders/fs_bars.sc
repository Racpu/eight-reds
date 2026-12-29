$input v_tex, v_fog, v_input1, v_input2, v_input3, v_input4, v_surface, v_smooth, v_edges, v_flat0, v_flat1, v_flat2, v_flat3, v_flat4, v_flat5, v_flat6

#include "material.sh"

// Gratings, grilles and chains whose bars are as thick as they are wide: the same as gfx_metal_bars.h. The box around each
// triangle comes from gfx_bgfx_bars.h.

SAMPLER2D(s_bars, 8); // Red: distance to the edge of a bar, negative inside. Green: half of its thickness.

uniform vec4 u_bars[2]; // Size of the map, half of the thickest bar, the size of a pixel at a distance of 1; near, far, samples, bias

#define BARS_SIZE     u_bars[0].xy
#define BARS_THICKEST u_bars[0].z
#define BARS_PIXEL    u_bars[0].w

// How far the line of sight can go before it leaves the triangle through this side
float until_side(float end, vec3 from, vec3 to, vec3 enter, vec3 dir, vec3 n)
{
	vec3 away = cross(to - from, n);
	float rate = dot(dir, away);
	return rate > 0.0 ? min(end, dot(from - enter, away) / rate) : end;
}

void main()
{
	vec3 n = v_flat0.xyz;
	vec3 camera = vec3(v_flat0.w, v_flat1.xy);
	vec3 sun = vec3(v_flat1.zw, v_flat2.x);
	vec3 p0 = v_flat2.yzw;
	vec3 p1 = v_flat3.xyz;
	vec3 p2 = vec3(v_flat3.w, v_flat4.xy);
	vec3 gu = vec3(v_flat4.zw, v_flat5.x);
	vec3 gv = v_flat5.yzw;
	float scale = v_flat6.x;
	float thick = v_flat6.y;
	vec3 enter = v_surface.xyz;

	// Goes from where the line of sight enters the box to the first bar. Something that it just misses covers a part of the pixel.
	float from = length(enter - camera);
	float z = dot(enter - p0, n);
	vec3 dir = (enter - camera) / max(from, 0.001);
	float dz = dot(dir, n);
	float end = dz > 1e-5 ? (thick - z) / dz : dz < -1e-5 ? (-thick - z) / dz : 1e6;
	end = until_side(end, p0, p1, enter, dir, n);
	end = until_side(end, p1, p2, enter, dir, n);
	end = until_side(end, p2, p0, enter, dir, n);
	end = max(end, 0.0);
	vec2 change = vec2(dot(gu, dir), dot(gv, dir));
	float lod = max(log2(BARS_PIXEL * from / scale) - 0.3, 0.0);
	float up = thick / BARS_THICKEST;
	float t = 0.0;
	float best = 1e6;
	float best_t = 0.0;
	float least = max(0.04 * thick, end / 28.0);
	bool hit = false;
	LOOP
	for (int i = 0; i < 30; i++)
	{
		vec2 m = texture2DLod(s_bars, v_tex + change * t, lod).rg;
		float height = abs(z + dz * t) - m.g * up;
		float gap = m.r > 0.0 ? max(m.r * scale, height) : height;
		if (gap <= 0.02 * thick)
		{
			hit = true;
			break;
		}
		float missed = gap / (BARS_PIXEL * (from + t));
		if (missed < best)
		{
			best = missed;
			best_t = t;
		}
		if (t >= end)
		{
			break;
		}
		t = min(t + max(gap * 0.9, least), end);
	}
	float samples = u_bars[1].z;
	float cover = floor((hit ? 1.0 : saturate(1.0 - best)) * samples + 0.5) / samples;
	if (cover <= 0.0)
	{
		discard;
	}
	t = hit ? t : best_t;
	float along = from + t;
	vec3 at = enter + dir * t;
	vec2 uv = v_tex + change * t;
	vec3 side = dz > 0.0 ? -n : n; // Of the plane that is seen

	// How the thickness changes around there gives the direction of the surface
	float wide = exp2(lod);
	vec2 e = vec2_splat(wide) / BARS_SIZE;
	vec2 right = texture2DLod(s_bars, uv + vec2(e.x, 0.0), lod).rg;
	vec2 left = texture2DLod(s_bars, uv - vec2(e.x, 0.0), lod).rg;
	vec2 below = texture2DLod(s_bars, uv + vec2(0.0, e.y), lod).rg;
	vec2 above = texture2DLod(s_bars, uv - vec2(0.0, e.y), lod).rg;
	vec2 slope = vec2(right.g - left.g, below.g - above.g) * 0.5 * up / e;
	vec2 inward = -vec2(right.r - left.r, below.r - above.r) * 0.5 / wide;
	float over = z + dz * t;
	vec3 normal = normalize(n * (abs(over) < 0.05 * thick ? 0.2 * dot(n, side) : sign(over)) - gu * slope.x - gv * slope.y);
	if (dot(normal, dir) > 0.0)
	{
		normal = normalize(normal - dir * (dot(normal, dir) + 0.02));
	}
	// The image is dark or empty at the very edge
	uv += inward * max(texture2DLod(s_bars, uv, lod).r + 2.0, 0.0) / BARS_SIZE;

	float seen = BARS_PIXEL * along;
	seen = max(seen, 0.7 * thick * (1.0 - smoothstep(0.2, 0.75, abs(dot(normal, n))))); // The image would become stripes on the sides
	vec3 dx = normalize(p1 - p0) * seen;
	vec3 dy = cross(n, dx);
	vec2 uvdx = vec2(dot(gu, dx), dot(gv, dx));
	vec2 uvdy = vec2(dot(gu, dy), dot(gv, dy));
	vec4 tex0 = vec4(texture2DGrad(s_tex0, uv, uvdx, uvdy).rgb, 1.0);
	Surface made = surface_of(tex0, uv, uvdx, uvdy, at, dx, dy, true, side, normal, side, vec4_splat(0.0), vec4_splat(0.0), 0.0, camera, sun);
	vec4 texel = combined(vec4(made.color, 1.0), vec4_splat(1.0), made.shine, v_fog, v_input1, v_input2, v_input3, v_input4, gl_FragCoord.xy);
	float away = v_surface.w * along / max(from, 0.001);
	float nearest = u_bars[1].x;
	float farthest = u_bars[1].y;
	gl_FragColor = vec4(texel.rgb, cover);
	gl_FragDepth = clamp(farthest * (away - nearest) / (farthest - nearest) / away - u_bars[1].w, gl_FragCoord.z, 1.0);
}
