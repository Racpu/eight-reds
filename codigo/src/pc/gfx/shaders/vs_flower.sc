$input a_position, i_data0, i_data1
$output v_plain

#include "plants.sh"

// Multi-variant 3D procedural flora & ground detail mesh (32 vertices):
// - Garden / wild 5-petal flowers
// - Lush 5-frond 3D leafy mini-bushes / wild ferns
// - Faceted 3D mossy rocks & companion pathside pebbles
void main()
{
	int k = int(a_position.x + 0.5);
	Tuft t = unpacked(i_data0, i_data1);
	float seed = t.random * 7.0 + 0.77;
	float r0 = number(seed);
	float r1 = number(seed + 3.1);
	float r2 = number(seed + 5.7);
	float r3 = number(seed + 8.3);
	float kind_rnd = number(seed + 11.9);
	vec3 p = t.position;
	float away = length(p - CAMERA);
	float kept = kept_at(away);
	float grown = saturate((kept - t.rank) / (0.25 * kept + 0.0001));
	vec3 up = vec3(t.lean.x, sqrt(max(1.0 - dot(t.lean, t.lean), 0.0)), t.lean.y);
	vec3 pound = pounded(p);
	vec2 push = mix(t.push, pound.xy * 0.95, pound.z);
	// Live radial parting around Mario as he runs through flowers & shrubs
	vec3 mp = p - PLAYER;
	float mdist = length(mp.xz);
	float mvert = falls(24.0, 74.0, abs(mp.y - 12.0));
	float mpush = falls(16.0, 62.0, mdist) * mvert;
	if (mpush > 0.001)
	{
		vec2 mdir = mp.xz / max(mdist, 1.0);
		push = mix(push, mdir * 0.95, mpush * 0.85);
	}
	grown *= outside_mud(before_turn(p), up);

	bool is_desert = (MEADOW > 2.5 && MEADOW < 3.5);
	bool is_snow = (MEADOW > 3.5);
	bool is_crystal = is_snow && kind_rnd < 0.40;
	bool is_rock = (is_desert && kind_rnd < 0.66) || (is_snow && !is_crystal)
	               || (MEADOW > 1.5 && MEADOW < 2.5 && kind_rnd < 0.28)
	               || (MEADOW > 0.5 && MEADOW < 1.5 && kind_rnd < 0.08);
	bool is_mushroom = !is_desert && !is_snow && !is_rock
	                   && ((MEADOW > 1.5 && kind_rnd >= 0.72 && kind_rnd < 0.80)
	                       || (MEADOW > 0.5 && MEADOW < 1.5 && kind_rnd >= 0.22 && kind_rnd < 0.29));
	bool is_bush = !is_rock && !is_crystal && !is_mushroom
	               && (is_desert
	                   || (MEADOW > 1.5 && MEADOW < 2.5 && kind_rnd < 0.72)
	                   || (MEADOW > 0.5 && MEADOW < 1.5 && kind_rnd < 0.22));

	float angle = r1 * 6.2832;
	vec3 at = p;
	vec3 color = vec3(0.5, 0.5, 0.5);

	if (is_crystal)
	{
		// Faceted glittering alpine ice crystal spires jutting out of snowdrifts
		vec3 rx_dir = normalize(cross(up, vec3(0.0, 0.0, 1.0)) + vec3(0.001, 0.0, 0.0));
		vec3 rz_dir = cross(rx_dir, up);
		float sc = grown * min(1.0 / sqrt(max(kept, 0.04)), 1.65);
		float rad = (5.5 + 5.5 * r0) * sc;
		float h_c = (13.0 + 14.0 * r2) * sc;
		vec3 ice_deep = vec3(0.46, 0.74, 0.94);
		vec3 ice_tip = vec3(0.90, 0.97, 1.00);
		if (k < 10)
		{
			at = p;
			color = ice_deep;
		}
		else if (k < 26)
		{
			int i = k - 10;
			if (i == 15)
			{
				at = p + up * h_c + (rx_dir * (r1 - 0.5) + rz_dir * (r3 - 0.5)) * (rad * 0.4);
				color = ice_tip * 1.15;
			}
			else
			{
				float a = angle + float(i) * 0.418879;
				vec3 out_d = rx_dir * cos(a) + rz_dir * sin(a);
				float spike = (i % 3 == 0) ? 0.58 : 0.10;
				float rr = (i % 3 == 0) ? 0.55 : 0.96;
				at = p + out_d * (rad * rr) + up * (h_c * spike);
				vec3 cn = normalize(out_d * 0.80 + up * 0.55);
				float glint = pow(saturate(dot(cn, normalize(SUN + normalize(CAMERA - p)))), 28.0);
				color = mix(ice_deep, ice_tip, spike + 0.35 * saturate(dot(cn, SUN))) + vec3_splat(glint * 0.55);
			}
		}
		else
		{
			// Smaller side crystal spire
			int i = k - 26;
			float pa = angle + 1.9;
			vec3 base_c = p + (rx_dir * cos(pa) + rz_dir * sin(pa)) * (rad * 0.85);
			vec3 lean_dir = normalize(up * 0.85 + (rx_dir * cos(pa) + rz_dir * sin(pa)) * 0.52);
			if (i == 0)
			{
				at = base_c + lean_dir * (h_c * 0.65);
				color = ice_tip * 1.10;
			}
			else
			{
				float a = pa + float(i - 1) * 1.256637;
				vec3 out_d = rx_dir * cos(a) + rz_dir * sin(a);
				at = base_c + out_d * (rad * 0.45) + up * (h_c * 0.08);
				color = mix(ice_deep, ice_tip, 0.35 + 0.40 * saturate(dot(normalize(out_d + up * 0.4), SUN)));
			}
		}
	}
	else if (is_mushroom)
	{
		// Charming 3D woodland toadstool / Mario-universe mushroom with tiny companion mushroom
		vec3 rx_dir = normalize(cross(up, vec3(0.0, 0.0, 1.0)) + vec3(0.001, 0.0, 0.0));
		vec3 rz_dir = cross(rx_dir, up);
		float sc = grown * min(1.0 / sqrt(max(kept, 0.04)), 1.75);
		float stem_h = (6.5 + 5.5 * r0) * sc;
		float cap_r = (6.2 + 4.8 * r2) * sc;
		float cap_h = (4.8 + 3.6 * r3) * sc;
		bool red_cap = r1 > 0.45;
		vec3 cap_col = red_cap ? mix(vec3(0.84, 0.14, 0.12), vec3(0.94, 0.24, 0.14), r3)
		                       : mix(vec3(0.58, 0.36, 0.18), vec3(0.74, 0.50, 0.26), r3);
		vec3 stem_col = vec3(0.94, 0.88, 0.74);
		float night_glow = saturate(1.0 - (DAY_LIGHT.r + DAY_LIGHT.g) * 0.72) * 0.32;
		if (k < 4)
		{
			vec3 to_cam = normalize(CAMERA - p);
			vec3 across = normalize(cross(to_cam, up));
			float thick = cap_r * 0.32;
			at = p + up * (stem_h * float(k / 2)) + across * (k == 0 || k == 2 ? -thick : thick);
			color = stem_col * (k < 2 ? 0.74 : 0.96);
		}
		else if (k < 10)
		{
			// Two small grass blades hugging the mushroom stem
			int leaf = (k - 4) / 3;
			int corner = k - 4 - 3 * leaf;
			float a = angle + (leaf == 0 ? 0.4 : 3.5);
			vec3 out_d = rx_dir * cos(a) + rz_dir * sin(a);
			vec3 side_d = -rx_dir * sin(a) + rz_dir * cos(a);
			at = p + out_d * (cap_r * 0.42);
			at += corner == 2 ? out_d * (cap_r * 0.55) + up * (stem_h * 0.85)
			                  : side_d * ((corner == 0 ? -1.0 : 1.0) * cap_r * 0.16);
			color = mix(vec3(0.15, 0.38, 0.07), vec3(0.30, 0.58, 0.12), corner == 2 ? 1.0 : 0.25);
		}
		else if (k < 26)
		{
			// Domed 3D mushroom cap with subtle pale spots
			int i = k - 10;
			vec3 cap_base = p + up * stem_h;
			if (i == 15)
			{
				at = cap_base + up * cap_h;
				color = mix(cap_col, vec3(0.98, 0.96, 0.90), red_cap ? 0.45 : 0.10) * (0.78 + 0.28 * saturate(dot(up, SUN))) + vec3(0.28, 0.36, 0.24) * night_glow;
			}
			else
			{
				float a = angle + float(i) * 0.418879;
				vec3 out_d = rx_dir * cos(a) + rz_dir * sin(a);
				float mid_ring = (i % 3 == 0) ? 1.0 : 0.0;
				float rr = mid_ring > 0.5 ? 0.68 : 1.0;
				float hh = mid_ring > 0.5 ? 0.62 : 0.04;
				at = cap_base + out_d * (cap_r * rr) + up * (cap_h * hh);
				vec3 cn = normalize(out_d * (mid_ring > 0.5 ? 0.55 : 0.88) + up * (mid_ring > 0.5 ? 0.84 : 0.42));
				float spot = (red_cap && mid_ring > 0.5) ? 0.72 : 0.0;
				vec3 col = mix(cap_col, vec3(0.98, 0.95, 0.88), spot);
				color = col * (0.56 + 0.48 * saturate(dot(cn, SUN))) + vec3(0.22, 0.30, 0.18) * night_glow;
			}
		}
		else
		{
			// Tiny baby mushroom beside the main toadstool
			int i = k - 26;
			float pa = angle + 2.1;
			vec3 bp = p + (rx_dir * cos(pa) + rz_dir * sin(pa)) * (cap_r * 1.05);
			float b_r = cap_r * 0.46;
			float b_h = stem_h * 0.58;
			if (i == 0)
			{
				at = bp + up * (b_h + cap_h * 0.45);
				color = cap_col * 0.95;
			}
			else
			{
				float a = pa + float(i - 1) * 1.256637;
				vec3 out_d = rx_dir * cos(a) + rz_dir * sin(a);
				at = bp + out_d * b_r + up * b_h;
				color = cap_col * 0.78;
			}
		}
	}
	else if (is_rock)
	{
		// 3D faceted boulder (mossy granite on grass, warm sandstone on desert, snow-capped slate on snow)
		vec3 rx_dir = normalize(cross(up, vec3(0.0, 0.0, 1.0)) + vec3(0.001, 0.0, 0.0));
		vec3 rz_dir = cross(rx_dir, up);
		float rad = (7.5 + 8.5 * r0) * grown * min(1.0 / sqrt(max(kept, 0.04)), 1.6);
		float h_rock = (4.8 + 5.8 * r2) * grown * min(1.0 / sqrt(max(kept, 0.04)), 1.6);
		vec3 stone_base = is_desert ? mix(vec3(0.76, 0.58, 0.36), vec3(0.86, 0.69, 0.46), r3)
		                : is_snow   ? mix(vec3(0.36, 0.42, 0.50), vec3(0.50, 0.56, 0.64), r3)
		                : mix(vec3(0.44, 0.42, 0.39), vec3(0.62, 0.60, 0.56), r3);
		vec3 moss_col = is_desert ? vec3(0.68, 0.50, 0.30) : is_snow ? vec3(0.90, 0.94, 0.99) : vec3(0.24, 0.42, 0.14);
		if (k < 4)
		{
			at = p;
			color = stone_base * 0.5;
		}
		else if (k < 10)
		{
			// Grass blades on meadows; collapsed inside rock on bare snow/desert
			if (is_desert || is_snow)
			{
				at = p;
				color = stone_base * 0.5;
			}
			else
			{
				int leaf = (k - 4) / 3;
				int corner = k - 4 - 3 * leaf;
				float a = angle + (leaf == 0 ? 0.5 : 3.4);
				vec3 out_d = rx_dir * cos(a) + rz_dir * sin(a);
				vec3 side_d = -rx_dir * sin(a) + rz_dir * cos(a);
				vec3 base_p = p + out_d * (rad * 0.82);
				at = corner == 2 ? base_p + out_d * (rad * 0.42) + up * (h_rock * 1.15)
				                 : base_p + side_d * ((corner == 0 ? -1.0 : 1.0) * rad * 0.16);
				color = mix(vec3(0.16, 0.38, 0.08), vec3(0.32, 0.60, 0.14), corner == 2 ? 1.0 : 0.25);
			}
		}
		else if (k < 26)
		{
			// Main rounded faceted 3D boulder dome
			int i = k - 10;
			if (i == 15)
			{
				vec3 crown_n = normalize(up + (rx_dir * (r1 - 0.5) + rz_dir * (r2 - 0.5)) * 0.25);
				at = p + up * h_rock;
				float ndl = 0.55 + 0.45 * saturate(dot(crown_n, SUN));
				vec3 top_col = is_snow ? mix(stone_base, vec3(0.92, 0.95, 1.0), 0.82) : stone_base;
				color = top_col * ndl * mix(vec3_splat(1.0), vec3(0.92, 0.98, 1.08), 0.30 * OPEN_SKY);
			}
			else
			{
				float a = angle + float(i) * 0.418879;
				float facet = 0.80 + 0.24 * sin(a * 3.0 + r0 * 6.28) + 0.14 * cos(a * 5.0 - r3 * 6.28);
				float rim_h = (i % 3 == 0 ? 0.36 : 0.08) * h_rock * (0.85 + 0.30 * r2);
				float rim_r = (i % 3 == 0 ? 0.78 : 1.02) * rad * facet;
				vec3 out_d = rx_dir * cos(a) + rz_dir * sin(a);
				vec3 rock_n = normalize(out_d * 0.78 + up * (i % 3 == 0 ? 0.62 : 0.24));
				at = p + out_d * rim_r + up * rim_h;
				float ndl = 0.42 + 0.58 * saturate(dot(rock_n, SUN));
				float accent = is_snow ? (i % 3 == 0 ? 0.42 : 0.12) : is_desert ? 0.18 : (i % 3 == 0 ? 0.18 : 0.42) * smoothstep(0.35, 0.85, r2);
				color = mix(stone_base, moss_col, accent) * ndl;
				color = mix(color, color * vec3(1.06, 0.98, 0.86), (1.0 - saturate(rock_n.y)) * 0.25);
			}
		}
		else
		{
			// Smaller companion pebble sitting snug beside the main rock
			int i = k - 26;
			float pa = angle + 1.55;
			vec3 p_center = p + (rx_dir * cos(pa) + rz_dir * sin(pa)) * (rad * 1.05);
			float prad = rad * 0.48;
			float ph = h_rock * 0.46;
			if (i == 0)
			{
				at = p_center + up * ph;
				color = (is_snow ? mix(stone_base, vec3(0.90, 0.94, 0.99), 0.65) : stone_base * 0.92) * (0.58 + 0.42 * saturate(dot(up, SUN)));
			}
			else
			{
				float a = pa + float(i - 1) * 1.256637;
				vec3 out_d = rx_dir * cos(a) + rz_dir * sin(a);
				vec3 rock_n = normalize(out_d * 0.75 + up * 0.45);
				at = p_center + out_d * prad + up * (ph * 0.12);
				color = stone_base * 0.86 * (0.45 + 0.55 * saturate(dot(rock_n, SUN)));
			}
		}
	}
	else if (is_bush)
	{
		// Lush 5-frond 3D leafy mini-bush / wild fern (or dry golden desert scrub in SSL)
		float gust = gust_at(p.xz);
		vec2 bend = WIND_DIRECTION * WIND * (0.55 * smoothstep(0.25, 0.8, gust) + 0.10 * sin(2.2 * TIME_NOW + 3.5 * BLOWN + r2 * 6.2832));
		bend += push * 1.65;
		vec3 stem = normalize(up + along_ground(bend, up));
		vec3 rx_dir = normalize(cross(stem, vec3(0.0, 0.0, 1.0)) + vec3(0.001, 0.0, 0.0));
		vec3 rz_dir = cross(rx_dir, stem);
		float scale_b = grown * min(1.0 / sqrt(max(kept, 0.03)), 1.85);
		float b_rad = (is_desert ? 11.0 + 9.0 * r0 : 15.0 + 13.0 * r0) * scale_b;
		float b_h = (is_desert ? 9.5 + 8.5 * r3 : 12.0 + 11.0 * r3) * scale_b * (1.0 - 0.42 * saturate(length(push)));
		vec3 dark_leaf = is_desert ? mix(vec3(0.46, 0.40, 0.18), vec3(0.54, 0.46, 0.22), r2)
		                           : mix(vec3(0.11, 0.28, 0.06), vec3(0.14, 0.34, 0.08), r2);
		vec3 bright_leaf = is_desert ? mix(vec3(0.70, 0.60, 0.28), vec3(0.78, 0.66, 0.34), r1)
		                             : mix(vec3(0.26, 0.56, 0.11), vec3(0.36, 0.66, 0.14), r1);
		if (k < 4)
		{
			float thick = 1.6 * scale_b;
			vec3 to_cam = normalize(CAMERA - p);
			vec3 across = normalize(cross(to_cam, stem));
			at = p + stem * (b_h * 0.45 * float(k / 2)) + across * (k == 0 || k == 2 ? -thick : thick);
			color = dark_leaf * 0.65;
		}
		else if (k < 10)
		{
			// Two lower broad shrub leaves
			int leaf = (k - 4) / 3;
			int corner = k - 4 - 3 * leaf;
			float a = angle + (leaf == 0 ? 0.8 : 3.9);
			vec3 out_d = rx_dir * cos(a) + rz_dir * sin(a);
			vec3 side_d = -rx_dir * sin(a) + rz_dir * cos(a);
			at = p + stem * (b_h * 0.16);
			at += corner == 2 ? out_d * (b_rad * 0.95) + stem * (b_h * 0.42)
			                  : side_d * ((corner == 0 ? -1.0 : 1.0) * b_rad * 0.24);
			color = mix(dark_leaf, bright_leaf, corner == 2 ? 0.80 : 0.15);
		}
		else if (k < 26)
		{
			// 5-frond radiating arching 3D bush canopy
			int i = k - 10;
			int part = i == 15 ? 3 : i - 3 * (i / 3);
			float a = angle + (float(i / 3) + (part == 1 ? 0.24 : part == 2 ? 0.76 : 0.0)) * 1.256637;
			float r = part == 3 ? 0.0 : part == 0 ? 0.32 : 1.0;
			float h_f = part == 3 ? 0.28 : part == 0 ? 0.62 : 0.78 + 0.22 * sin(float(i / 3) * 1.9 + r0 * 6.28);
			vec3 out_d = rx_dir * cos(a) + rz_dir * sin(a);
			at = p + out_d * (b_rad * r) + stem * (b_h * h_f);
			float tip_sun = 0.55 + 0.45 * saturate(dot(normalize(out_d * 0.5 + stem), SUN));
			color = mix(dark_leaf, bright_leaf, part == 3 ? 0.10 : part == 0 ? 0.45 : 0.92) * (0.78 + 0.36 * tip_sun);
			color *= mix(vec3_splat(1.0), vec3(0.92, 1.00, 1.08), (part == 1 || part == 2 ? 0.30 : 0.0) * OPEN_SKY);
		}
		else
		{
			// Central bright young-shoot crown
			int i = k - 26;
			float a = angle + 0.5 + float(i) * 1.04720;
			vec3 out_d = rx_dir * cos(a) + rz_dir * sin(a);
			float r = i == 0 ? 0.0 : 0.38;
			at = p + out_d * (b_rad * r) + stem * (b_h * (i == 0 ? 0.55 : 0.96));
			color = bright_leaf * (i == 0 ? 0.72 : 1.12);
		}
	}
	else
	{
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
		height *= 1.0 + 0.15 * min(MEADOW, 1.0);
		// Not all at the same time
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
	}
	gl_Position = to_clip(at);
	color = saturate(color * (0.9 + 0.2 * r2) * (1.0 - 0.16 * RAIN) * t.shade.rgb);
	v_plain = mix(color, FOG, t.shade.a);
}
