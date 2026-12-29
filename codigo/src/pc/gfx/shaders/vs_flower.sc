$input a_position, i_data0, i_data1
$output v_plain

#include "plants.sh"

// Multi-mesh 3D procedural flowers & biome rocks vertex shader:
// - a_position.w == 0  (sPlants.flower): 5-petal garden & meadow wildflowers
// - a_position.w 10..12 (sPlants.rock):  Sculpted 3-stone 3D boulders, river-pebble clusters, stepping slabs & ice crystals
void main()
{
	int part = int(a_position.w + 0.5);
	Tuft t = unpacked(i_data0, i_data1);
	float seed = t.random * 7.0 + 0.77;
	float r0 = number(seed);
	float r1 = number(seed + 3.1);
	float r2 = number(seed + 5.7);
	float r3 = number(seed + 8.3);
	float sub_rnd = number(seed + 17.3);

	vec3 p = t.position;
	float away = length(p - CAMERA);
	float kept = kept_at(away);
	float grown = saturate((kept - t.rank) / (0.25 * kept + 0.0001));
	vec3 up = vec3(t.lean.x, sqrt(max(1.0 - dot(t.lean, t.lean), 0.0)), t.lean.y);
	vec3 pound = pounded(p);
	vec2 push = mix(t.push, pound.xy * 0.95, pound.z);

	// Live radial parting around Mario as he runs through flowers
	vec3 mp = p - PLAYER;
	float mdist = length(mp.xz);
	float mvert = falls(24.0, 76.0, abs(mp.y - 16.0));
	float mpush = falls(16.0, 64.0, mdist) * mvert;
	if (mpush > 0.001)
	{
		vec2 mdir = mp.xz / max(mdist, 1.0);
		push = mix(push, mdir * 0.96, mpush * 0.88);
	}
	grown *= outside_mud(before_turn(p), up);

	float angle = r1 * 6.2832;
	vec3 at = p;
	vec3 color = vec3(0.5, 0.5, 0.5);

	if (part >= 10)
	{
		// === SCULPTED 3D ANGULAR BOULDERS, STEPPING SLABS, MULTI-COLOR PEBBLES & ICE CRYSTALS ===
		bool is_desert = (MEADOW > 22.5 && MEADOW < 23.5);
		bool is_snow = (MEADOW > 23.5 && MEADOW < 24.5);
		bool is_mountain = (MEADOW > 24.5);
		// Snow levels feature gleaming ice crystal clusters & rare frost-mantled flat ledges (no dark grey blobs!)
		int rock_style = is_snow   ? (sub_rnd < 0.72 ? 3 : 2)
		               : is_desert ? (sub_rnd < 0.45 ? 0 : sub_rnd < 0.78 ? 2 : 1)
		               : (sub_rnd < 0.36 ? 0 : sub_rnd < 0.68 ? 2 : 1);

		vec3 rx_dir = normalize(cross(up, vec3(0.0, 0.0, 1.0)) + vec3(0.001, 0.0, 0.0));
		vec3 rz_dir = cross(rx_dir, up);
		float ca = cos(angle);
		float sa = sin(angle);
		vec3 basis_x = rx_dir * ca + rz_dir * sa;
		vec3 basis_z = -rx_dir * sa + rz_dir * ca;

		vec3 lp = a_position.xyz;
		vec3 center = part == 10 ? vec3(0.00, 0.34, 0.00)
		            : part == 11 ? vec3(0.68, 0.22, 0.24)
		            : vec3(-0.60, 0.14, 0.44);
		vec3 rel = lp - center;
		vec3 rn = normalize(rel + vec3(0.0, 1e-4, 0.0));

		float crag = 1.0 + 0.22 * sin(rn.x * 5.2 + r0 * 6.28) * cos(rn.z * 4.4 - r2 * 6.28)
		                 + 0.12 * sin(rn.y * 6.5 + r3 * 6.28);
		float size_r = (0.76 + 0.56 * r0) * grown;
		float rad_xz = 32.0 * size_r;
		float h_y = 22.0 * size_r;

		if (rock_style == 0)
		{
			// Angular grounded outcrop boulder with crisp bevelled top
			vec3 ang = rel * crag;
			ang.y = clamp(ang.y, -0.42, 0.42) * 0.92;
			lp = center + ang;
			if (part == 12 && r2 < 0.42)
			{
				lp = center * 0.15;
			}
			rad_xz = 35.0 * size_r;
			h_y = 24.0 * size_r;
		}
		else if (rock_style == 1)
		{
			// Low flat multi-colored river-pebble & cobble cluster seated deeply in turf/sand
			vec3 spread = part == 10 ? vec3(0.0, -0.04, 0.0)
			            : part == 11 ? vec3(0.28, -0.02, 0.18)
			            : vec3(-0.26, 0.00, 0.22);
			lp = (center + spread) + rel * vec3(1.06, 0.62, 0.94);
			rad_xz = 29.0 * size_r;
			h_y = 18.0 * size_r;
		}
		else if (rock_style == 2)
		{
			// Wide stratified stepping slab / shelf stone hugging the ground
			vec3 flat_rel = rel;
			flat_rel.y = clamp(flat_rel.y, -0.38, 0.20) * 0.85;
			lp = vec3(center.x * 0.90, center.y * 0.52, center.z * 0.90) + flat_rel * (1.02 + 0.16 * crag);
			if (part == 12)
			{
				lp = vec3(-0.82, 0.12, 0.48) + rel * vec3(0.92, 0.44, 0.88);
			}
			rad_xz = (is_snow ? 34.0 : 42.0) * size_r;
			h_y = (is_snow ? 14.0 : 17.0) * size_r;
		}
		else
		{
			// Faceted glacier ice crystal cluster (translucent sky-cyan to frost-white tips)
			vec3 tilt_c = part == 10 ? vec3(0.0, 0.0, 0.0)
			            : part == 11 ? vec3(0.36, 0.0, 0.18)
			            : vec3(-0.32, 0.0, 0.26);
			float tip_pinch = saturate(1.12 - max(rn.y, 0.0) * 0.72);
			vec3 spire = vec3(rel.x * 0.48 * tip_pinch, rel.y * 1.50, rel.z * 0.48 * tip_pinch);
			spire.xz += tilt_c.xz * max(rel.y + 0.3, 0.0);
			lp = vec3(center.x * 0.72, center.y * 1.18, center.z * 0.72) + spire;
			rad_xz = 21.0 * size_r;
			h_y = 34.0 * size_r;
		}

		vec3 world_off = basis_x * (lp.x * rad_xz) + up * (lp.y * h_y - 4.8 * grown) + basis_z * (lp.z * rad_xz);
		at = p + world_off;

		vec3 wn = normalize(basis_x * rn.x + up * (rn.y * (rock_style == 2 ? 1.65 : 1.15)) + basis_z * rn.z);
		float ndl = 0.46 + 0.54 * saturate(dot(wn, SUN));
		float top_face = smoothstep(0.24, 0.74, dot(wn, up));

		if (rock_style == 3)
		{
			// Diverse glacier crystal tones: aquamarine, ice-sapphire, and sparkling frost-white
			vec3 ice_a = vec3(0.42, 0.76, 0.98);
			vec3 ice_b = vec3(0.56, 0.86, 0.96);
			vec3 ice_c = vec3(0.48, 0.68, 0.96);
			vec3 ice_deep = r3 < 0.45 ? mix(ice_a, ice_b, r2) : mix(ice_a, ice_c, r2);
			vec3 ice_tip = vec3(0.92, 0.99, 1.00);
			float glint = pow(saturate(dot(wn, normalize(SUN + normalize(CAMERA - at)))), 22.0);
			color = mix(ice_deep, ice_tip, saturate(lp.y * 0.82) * 0.72 + 0.28 * ndl) + vec3_splat(glint * 0.65);
		}
		else
		{
			float geo_n = noise3(vec3(p.x / 680.0, 2.0, p.z / 680.0));
			float part_pick = fract(r3 + (part == 10 ? 0.0 : part == 11 ? 0.37 : 0.71));
			vec3 stone_base;
			vec3 top_accent;
			if (is_desert)
			{
				vec3 ochre = vec3(0.84, 0.56, 0.28);
				vec3 terra = vec3(0.76, 0.38, 0.22);
				vec3 cream_sand = vec3(0.90, 0.78, 0.54);
				vec3 rose_sand = vec3(0.82, 0.50, 0.36);
				stone_base = part_pick < 0.30 ? mix(ochre, cream_sand, r2)
				           : part_pick < 0.62 ? mix(terra, rose_sand, r2)
				           : mix(ochre, terra, smoothstep(0.20, 0.80, geo_n));
				stone_base *= 0.88 + 0.22 * sin(lp.y * 16.0 + r1 * 6.28);
				top_accent = vec3(0.92, 0.82, 0.60);
			}
			else if (is_snow)
			{
				// Bright frost-blue & pale alpine quartz outcrops heavily dusted with snow (blends softly into snowfields!)
				vec3 alpine_ice = vec3(0.68, 0.78, 0.90);
				vec3 pale_quartz = vec3(0.80, 0.85, 0.92);
				vec3 soft_slate = vec3(0.58, 0.68, 0.80);
				stone_base = part_pick < 0.45 ? mix(alpine_ice, pale_quartz, r2) : mix(soft_slate, alpine_ice, r2);
				top_accent = vec3(0.95, 0.98, 1.00);
			}
			else
			{
				// Rich natural multi-mineral palette: sandstone ochre, warm terracotta, cream limestone, warm brown granite & mossy blue-stone
				vec3 sandstone   = vec3(0.78, 0.62, 0.40);
				vec3 terracotta  = vec3(0.70, 0.46, 0.34);
				vec3 limestone   = vec3(0.82, 0.77, 0.66);
				vec3 river_brown = vec3(0.60, 0.50, 0.40);
				vec3 sage_stone  = vec3(0.50, 0.58, 0.52);
				stone_base = part_pick < 0.24 ? mix(sandstone, limestone, r2)
				           : part_pick < 0.46 ? mix(terracotta, sandstone, r2)
				           : part_pick < 0.68 ? mix(river_brown, sandstone, r2)
				           : part_pick < 0.86 ? mix(limestone, river_brown, geo_n)
				           : mix(sage_stone, limestone, r2);
				if (is_mountain)
				{
					vec3 canyon_red = vec3(0.68, 0.42, 0.30);
					vec3 highland_tan = vec3(0.74, 0.60, 0.42);
					stone_base = mix(stone_base, mix(canyon_red, highland_tan, geo_n), 0.42);
				}
				// Subtle mineral banding & per-stone contrast inside clusters
				stone_base *= 0.92 + 0.14 * sin(lp.y * 12.0 + r1 * 6.28);
				top_accent = is_mountain ? vec3(0.32, 0.50, 0.18) : vec3(0.24, 0.54, 0.16);
			}
			float accent_amt = is_snow   ? (0.48 + 0.48 * top_face)
			                 : is_desert ? top_face * 0.34
			                 : top_face * (rock_style == 1 ? 0.16 : 0.52 * smoothstep(0.18, 0.78, r2));
			color = mix(stone_base, top_accent, accent_amt) * ndl;
			color *= mix(0.74, 1.06, saturate(lp.y * 1.45));
			color *= mix(vec3(1.05, 0.98, 0.89), vec3(0.92, 0.98, 1.08), top_face * 0.36 * OPEN_SKY);
		}
	}
	else
	{
		// === 5-PETAL FLOWERS (GARDEN BEDS & MEADOWS, VISIBLE ACROSS THE WHOLE LEVEL) ===
		int k = int(a_position.x + 0.5);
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
		float size = (large ? 10.5 + 3.0 * r1 : 6.8 + 2.4 * r1) * grown * min(1.0 / sqrt(max(kept, 0.12)), 1.45);
		float height = (large ? 22.0 + 9.0 * r3 : 16.0 + 9.0 * r3) * grown * (1.0 - 0.55 * saturate(length(push)));
		height *= 1.0 + 0.15 * min(MEADOW, 1.0);
		float closed = 1.0 - smoothstep(0.0, 1.0, saturate(OPEN * 1.6 - 0.6 * r1));
		float hangs = smoothstep(0.0, 1.0, saturate(DROOP * 1.5 - 0.5 * r0));

		float gust = gust_at(p.xz);
		vec2 aside = vec2(cos(angle), sin(angle));
		vec2 bend = aside * 0.22;
		bend += WIND_DIRECTION * WIND * (0.8 * smoothstep(0.25, 0.8, gust) + 0.14 * sin(2.5 * TIME_NOW + 4.0 * BLOWN + r2 * 6.2832));
		bend += push * 2.0 + aside * hangs * (0.25 + 0.35 * r2);
		vec3 stem = normalize(up + along_ground(bend, up));
		vec3 to_camera = normalize(CAMERA - p);
		vec3 across = normalize(cross(to_camera, stem));
		float thick = max(0.45, 0.5 * PIXEL * away);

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
			vec3 axis = normalize(stem * (1.0 - 1.25 * hangs) + (0.35 * (1.0 - closed) + 0.75 * hangs) * vec3(aside.x, 0.0, aside.y));
			vec3 x = normalize(cross(axis, vec3(0.0, 0.0, 1.0)));
			vec3 y = cross(x, axis);
			vec3 middle = p + stem * height;
			if (k < 26)
			{
				int i = k - 10;
				int part_f = i == 15 ? 3 : i - 3 * (i / 3);
				float a = angle + (float(i / 3) + (part_f == 1 ? 0.27 : part_f == 2 ? 0.73 : 0.0)) * 1.256637;
				float r = part_f == 3 ? 0.0 : part_f == 0 ? 0.40 * (1.0 - 0.3 * closed) : mix(0.97, 0.17, closed);
				float along = part_f == 3 ? 0.0 : part_f == 0 ? 0.42 * closed : mix(0.16, 1.10, closed);
				at = middle + (x * cos(a) + y * sin(a)) * size * r + axis * size * along;
				color = petals * (part_f == 3 ? 0.7 : part_f == 0 ? 0.78 : part_f == 1 ? 1.08 : 1.0);
				vec3 back = petals * (part_f == 1 ? 0.90 : 0.82);
				if (part_f == 3)
				{
					back = vec3(0.20, 0.46, 0.08);
				}
				else if (part_f == 0)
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
	}
	gl_Position = to_clip(at);
	color = saturate(color * (0.9 + 0.2 * r2) * (1.0 - 0.16 * RAIN) * t.shade.rgb);
	v_plain = mix(color, FOG, t.shade.a);
}
