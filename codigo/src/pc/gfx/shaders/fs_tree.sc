$input v_world, v_direction, v_facing, v_leaf, v_light

#include "trees.sh"

SAMPLER2DARRAY(s_leaves, 0);
SAMPLER2D(s_bark, 1);
SAMPLER2D(s_bark_relief, 2);

// The alpha is how much of the pixel is covered. What is written in its place marks the tree as a caster.
void main()
{
	vec3 world = v_world.xyz;
	float open_part = v_world.w;
	float phase = v_direction.w;
	float height = v_facing.w;
	vec2 uv = v_leaf.xy;
	int part = int(v_leaf.z + 0.5);
	vec3 view = CAMERA - world;
	float away = length(view);
	view /= max(away, 0.001);
	vec3 n = normalize(v_direction.xyz);
	vec3 face = normalize(v_facing.xyz);
	float dull = 1.0 - 0.45 * RAIN - 0.2 * SNOW;
	float cover = 1.0;
	vec3 color;

	// As these need the pixels next to it, for all parts
	vec2 dx = dFdx(uv) * 512.0;
	vec2 dy = dFdy(uv) * 512.0;
	vec3 flat_side = cross(dFdx(world), dFdy(world));
	// Leaves that are seen from the side get less blurred than they would with their longest direction alone
	float longest = max(dot(dx, dx), dot(dy, dy));
	float area = abs(dx.x * dy.y - dx.y * dy.x);
	// A little blurred, as a sharp image twinkles when the camera moves
	float level = max(0.5 * log2(max(max(area, longest / 16.0), 1e-6)), 0.0) + mix(0.6, 1.2, smoothstep(900.0, 2200.0, away));
	vec4 leaf = texture2DArrayLod(s_leaves, vec3(uv, float(clamp(part - 1, 0, 2))), level);
	vec4 relief = texture2D(s_bark_relief, uv);
	vec3 bark = texture2D(s_bark, uv).rgb;
	if (part == 1 || part == 2)
	{
		// Those that are seen from their edge would be thin lines that come and go
		float turned_to = abs(dot(flat_side, view)) / max(length(flat_side), 1e-9);
		leaf.a *= part == 1 ? smoothstep(0.04, 0.30, turned_to) : smoothstep(0.02, 0.16, turned_to);
	}
	float edge = max(fwidth(leaf.a), 0.0001);

	BRANCH
	if (part == 0 || part == 4)
	{
		float hollow = 1.0;
		if (part == 4)
		{
			color = vec3(0.33, 0.20, 0.09) * (0.75 + 0.5 * noise3(world / 2.5));
		}
		else
		{
			color = vec3(0.40, 0.27, 0.16) * (0.65 + 0.7 * noise3(vec3(uv.x * 26.0, uv.y * 5.0, 1.0)));
			if (PHOTO > 0.5)
			{
				vec3 along = normalize(vec3(0.001, 1.001, 0.001) - n * n.y);
				vec3 across = cross(along, n);
				n = normalize(n - 0.9 * ((relief.x * 2.0 - 1.0) * across + (relief.y * 2.0 - 1.0) * along));
				hollow = mix(0.45, 1.1, smoothstep(0.2, 0.7, relief.b));
				color = bark * vec3(1.30, 1.02, 0.80);
			}
			if (KIND > 3.5)
			{
				// Rings where leaves used to be
				float ring = fract(height / 15.0 + 0.25 * noise3(vec3(uv.x * 9.0, height / 40.0, 0.0)));
				color = mix(color, vec3(0.62, 0.50, 0.36) * (0.7 + 0.5 * dot(color, vec3_splat(0.6))), 0.6);
				hollow *= mix(0.5, 1.1, smoothstep(0.0, 0.25, ring)) * mix(1.0, 0.82, ring);
				n = normalize(n + vec3(0.0, 0.5 * (0.5 - ring), 0.0));
			}
			else if (SNOW == 0.0)
			{
				// Moss at the foot
				float moss = smoothstep(0.52, 0.72, noise3(world / 13.0)) * falls(10.0, 110.0, height);
				color = mix(color, vec3(0.20, 0.34, 0.08), 0.65 * moss);
			}
		}
		float light = 0.55 + 0.75 * saturate(0.25 + 0.75 * dot(n, SUN)) * dull;
		color *= light * hollow * mix(0.55, 1.0, open_part) * (1.0 - 0.30 * RAIN);
		color += vec3_splat(RAIN * 0.22 * pow(saturate(dot(n, normalize(view + SUN))), 30.0));
		color += vec3_splat(RAIN * 0.08 * pow(1.0 - saturate(dot(n, view)), 3.0));
		// Snow blown against one side, and on top of the branches
		float snow = SNOW * max(smoothstep(0.25, 0.6, n.y + 0.35 * (noise3(world / 7.0) - 0.5)),
		                        0.9 * smoothstep(0.62, 0.86, dot(n, vec3(-0.918194, 0.229549, -0.321368)) + 0.5 * (noise3(world / 11.0) - 0.5)));
		color = mix(color, vec3(0.86, 0.91, 0.98) * (0.55 + 0.45 * light), snow);
	}
	else
	{
		if (part == 5)
		{
			leaf = vec4(0.25 + 0.5 * noise3(world / 6.0), 0.4, 0.6, 1.0);
			edge = 0.0001;
		}
		cover = saturate((leaf.a - 0.5) / edge + 0.5);
		if (cover * SAMPLES < 0.5) discard;

		// Keep world-stable outward face orientation for sun lighting & snow so leaves NEVER snap lit/shadowed when Mario moves!
		vec3 shade_face = dot(face, n) < 0.0 ? -face : face;
		float view_align = abs(dot(face, view));
		vec3 view_face = dot(face, view) < 0.0 ? -face : face;
		vec3 light_color = vec3(0.46, 0.76, 0.16);
		vec3 dark_color = vec3(0.10, 0.31, 0.04);
		if (part == 1 || part == 5)
		{
			dark_color = vec3(0.09, 0.36, 0.03);
			light_color = vec3(0.42, 0.90, 0.10);
		}
		else if (part == 2)
		{
			dark_color = vec3(0.02, 0.14, 0.05);
			light_color = vec3(0.25, 0.60, 0.20);
		}
		color = mix(dark_color, light_color, saturate(part == 2 ? (leaf.r - 0.5) * 1.6 + 0.3 * uv.y : leaf.r * 1.35 - 0.28));
		// No two twigs have quite the same green
		color *= mix(vec3(0.84, 0.92, 0.80), vec3(1.20, 1.06, 1.05), phase);
		if (leaf.b < 0.35 && part != 3)
		{
			color = vec3(0.27, 0.18, 0.09); // Wood
		}
		color = mix(color, vec3(0.60, 0.42, 0.17) * (0.4 + 0.8 * leaf.r), v_leaf.w);

		float open_here = open_part * (part == 2 ? 0.38 + 0.62 * smoothstep(0.05, 0.75, uv.y) : 1.0);
		float toward = dot(normalize(n * 0.75 + shade_face * 0.35), SUN);
		float direct = smoothstep(-0.35, 0.95, toward) * smoothstep(0.15, 0.95, open_here) * dull;
		vec3 light = mix(vec3(0.50, 0.57, 0.50), vec3(0.64, 0.68, 0.66), n.y * 0.5 + 0.5) * (0.42 + 0.68 * open_here) + vec3(1.0, 0.93, 0.78) * 0.80 * direct;
		// The sun shines through the leaves
		float through = pow(saturate(dot(-view, SUN)), 3.0) * leaf.b * open_here * dull;
		light += vec3(0.75, 0.95, 0.25) * 0.8 * through;
		color *= light;
		// Wet leaves are darker but shine (smoothly attenuated at grazing edge so specular never snaps!)
		color *= 1.0 - 0.20 * RAIN;
		float shine = pow(saturate(dot(normalize(view_face + 0.4 * n), normalize(view + SUN))), mix(18.0, 40.0, RAIN)) * smoothstep(0.05, 0.35, view_align);
		color += vec3(0.85, 0.95, 1.0) * shine * open_here * (part == 2 ? 0.05 : 0.10) * (1.0 + 2.6 * RAIN);
		color = mix(color, vec3(0.80, 0.62, 0.38) * (0.35 + 0.6 * dot(light, vec3_splat(0.4))), 0.28 * DUST);

		// Snow stays on what lies flat, more on the tops, and hides the green only where the twigs are dense
		float above = smoothstep(0.05, 0.6, shade_face.y) * 0.75 + 0.25 * smoothstep(-0.2, 0.7, n.y);
		float drift = 0.5 + 0.9 * noise3(world / 26.0);
		float held = part == 2 ? smoothstep(0.25, 0.75, leaf.g + 0.35 * (SNOW - 0.6)) : smoothstep(0.1, 0.8, leaf.g);
		float snow = saturate(SNOW * above * drift * held * 1.25 * smoothstep(0.1, 0.6, open_here));
		color = mix(color, vec3(0.90, 0.95, 1.02) * (0.52 + 0.40 * dot(light, vec3_splat(0.35))), snow);
	}
	gl_FragColor = vec4(saturate(color), cover);
}
