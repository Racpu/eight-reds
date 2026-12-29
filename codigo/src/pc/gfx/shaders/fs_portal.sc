$input v_world

#include <bgfx_shader.sh>
#include "scene.sh"
#include "noise.sh"

SAMPLER2D(s_portal, 0);

// [0]: door_x, door_floor_y, door_z, kind (1 = outside->inside castle, 2 = inside->outside garden)
// [1]: cap_pos.xyz, cap_valid (1 if live capture exists)
// [2]: cap_axis_x.xyz, cap_tan_half_fov
// [3]: cap_axis_y.xyz, cap_aspect
// [4]: cap_axis_z.xyz, outdoor_night (0..1)
// [5]: cap_day_light.rgb, rain_amount
// [6]: outdoor_sky_top.rgb, outdoor_brightness
uniform vec4 u_portal[7];

#define DOOR_POS    u_portal[0].xyz
#define PORTAL_KIND u_portal[0].w
#define CAP_POS     u_portal[1].xyz
#define CAP_VALID   u_portal[1].w
#define CAP_X       u_portal[2].xyz
#define CAP_TAN     u_portal[2].w
#define CAP_Y       u_portal[3].xyz
#define CAP_ASPECT  u_portal[3].w
#define CAP_Z       u_portal[4].xyz
#define OUT_NIGHT   u_portal[4].w
#define CAP_LIGHT   u_portal[5].rgb
#define OUT_RAIN    u_portal[5].w
#define SKY_TOP     u_portal[6].rgb
#define OUT_BRIGHT  u_portal[6].w

// Height of Peach's Castle exterior arched stone bridge above the doorway floor (y=803 -> crest y=906 at d=1850..2150)
float stone_bridge_y(float z)
{
	if (z <= 1028.0 || z >= 3055.0)
	{
		return 0.0;
	}
	float u = (z - 1028.0) / (3055.0 - 1028.0);
	return 103.0 * sin(u * 3.14159265);
}

// 3D raycasted Peach's Castle main hall matched to exact SM64 coordinates:
// entrance vestibule (z=0..640), checkered marble floor + central red carpet with gold trim,
// sun medallion (z=1300..1650), and grand central marble staircase climbing to y=512 (z=2050..2650).
vec3 castle_hall_diorama(vec3 p, int hit_kind)
{
	vec3 col = vec3(0.84, 0.78, 0.64);
	float dist = length(p);

	if (hit_kind == 0)
	{
		// Floor: checkered light/dark marble tiles
		float tx = floor(p.x / 170.0);
		float tz = floor(p.z / 170.0);
		float checker = mod(tx + tz, 2.0);
		float vein = noise3(vec3(p.x / 95.0, p.z / 95.0, 2.0)) * 0.65 + noise3(vec3(p.x / 28.0, p.z / 28.0, 7.0)) * 0.35;
		vec3 light_marble = vec3(0.88, 0.85, 0.80) * (0.92 + 0.14 * vein);
		vec3 dark_marble = vec3(0.45, 0.44, 0.48) * (0.88 + 0.20 * vein);
		vec2 cell_f = abs(fract(p.xz / 170.0) - vec2_splat(0.5));
		float grout = smoothstep(0.47, 0.50, max(cell_f.x, cell_f.y));
		col = mix(light_marble, dark_marble, checker);
		col *= 1.0 - 0.20 * grout;

		// Subtle sunlit reflection from the center skylight
		float floor_glow = exp(-length(p.xz - vec2(0.0, 1450.0)) / 820.0);
		col += vec3(0.18, 0.16, 0.11) * floor_glow;

		// Royal red carpet running from the front doors into the hall and from the sun medallion to the grand stairs
		float ax = abs(p.x);
		vec2 sd = p.xz - vec2(0.0, 1460.0);
		float sr = length(sd);
		if (ax < 188.0 && p.z < 2120.0 && sr > 295.0)
		{
			float weave = noise3(vec3(p.x / 14.0, p.z / 14.0, 11.0));
			vec3 red = vec3(0.68, 0.09, 0.10) * (0.88 + 0.20 * weave);
			vec3 gold = vec3(0.90, 0.70, 0.22) * (0.90 + 0.18 * weave);
			float border = smoothstep(154.0, 162.0, ax) * (1.0 - smoothstep(180.0, 188.0, ax));
			float carpet_mask = 1.0 - smoothstep(182.0, 188.0, ax);
			col = mix(col, mix(red, gold, border), carpet_mask);
		}

		// Iconic golden sun carpet medallion in the center of the main hall (z ~ 1460)
		if (sr < 315.0)
		{
			float ang = atan2(sd.y, sd.x);
			float rays = 0.5 + 0.5 * cos(ang * 8.0);
			float disc = 1.0 - smoothstep(138.0, 158.0, sr);
			float star = 1.0 - smoothstep(180.0 + 78.0 * rays, 204.0 + 78.0 * rays, sr);
			float ring = smoothstep(260.0, 278.0, sr) * (1.0 - smoothstep(292.0, 310.0, sr));
			vec3 bg = mix(vec3(0.12, 0.14, 0.42), vec3(0.45, 0.16, 0.62), 0.35 + 0.35 * rays);
			vec3 sun_col = mix(vec3(0.95, 0.52, 0.10), vec3(1.0, 0.88, 0.28), disc);
			float med_mask = 1.0 - smoothstep(298.0, 312.0, sr);
			col = mix(col, mix(bg, sun_col, max(star * 0.94, ring * 0.90)), med_mask);
		}
	}
	else if (hit_kind == 4)
	{
		// Grand central marble staircase (z = 2050..2650, climbing from y = 0 to y = 512) with red carpet runner & gold borders
		float step_f = fract(p.y / 25.6);
		float riser = smoothstep(0.0, 0.14, step_f);
		float step_shade = mix(0.68, 1.00, riser) * (0.90 + 0.10 * smoothstep(0.4, 0.95, step_f));
		float vein = noise3(vec3(p.x / 80.0, p.y / 60.0, 4.0));
		vec3 marble = vec3(0.88, 0.86, 0.82) * (0.92 + 0.14 * vein);

		float ax = abs(p.x);
		if (ax < 185.0)
		{
			float weave = noise3(vec3(p.x / 14.0, p.z / 14.0, 11.0));
			vec3 red = vec3(0.68, 0.09, 0.10) * (0.88 + 0.20 * weave);
			vec3 gold = vec3(0.90, 0.70, 0.22) * (0.90 + 0.18 * weave);
			float border = smoothstep(152.0, 160.0, ax) * (1.0 - smoothstep(177.0, 185.0, ax));
			marble = mix(red, gold, border);
		}
		else if (ax > 490.0 && ax < 555.0)
		{
			// Marble stair balustrades on both sides
			marble = vec3(0.82, 0.79, 0.74) * (0.94 + 0.12 * vein);
		}
		col = marble * step_shade;
	}
	else if (hit_kind == 1)
	{
		// Hall side walls & entrance foyer: warm classic cream plaster + wood trim + painted hills/sky mural + fluted marble pillars
		float plaster = noise3(vec3(p.z / 70.0, p.y / 70.0, 3.0)) * 0.6 + noise3(vec3(p.z / 22.0, p.y / 22.0, 9.0)) * 0.4;
		vec3 lower = mix(vec3(0.84, 0.72, 0.48), vec3(0.75, 0.70, 0.50), saturate(p.y / 420.0)) * (0.91 + 0.16 * plaster);
		float hill = 470.0 + 95.0 * sin(p.z * 0.0045) + 45.0 * cos(p.z * 0.011);
		float cloud = smoothstep(0.56, 0.78, noise3(vec3(p.z / 240.0, (p.y - 680.0) / 140.0, 19.0)));
		vec3 sky_mural = mix(vec3(0.32, 0.64, 0.95), vec3(0.95, 0.97, 1.0), cloud * 0.82);
		vec3 upper = p.y < hill ? vec3(0.28, 0.64, 0.24) * (0.90 + 0.16 * plaster) : sky_mural;
		col = mix(lower, upper, smoothstep(405.0, 425.0, p.y));
		float trim = smoothstep(395.0, 405.0, p.y) * (1.0 - smoothstep(420.0, 430.0, p.y));
		col = mix(col, vec3(0.26, 0.16, 0.09), trim);
		// Fluted marble columns along the hall
		if (p.z > 650.0)
		{
			float col_u = abs(fract(p.z / 540.0) - 0.5) * 540.0;
			if (col_u < 62.0)
			{
				float flute = 0.88 + 0.12 * cos(col_u * 0.35);
				col = mix(col, vec3(0.90, 0.89, 0.86) * flute, 1.0 - smoothstep(50.0, 62.0, col_u));
			}
		}
	}
	else if (hit_kind == 2)
	{
		// Far back wall above the mezzanine landing (y >= 512): cream plaster, central big star door & upper sky mural
		float plaster = noise3(vec3(p.x / 75.0, p.y / 75.0, 5.0));
		vec3 wall = mix(vec3(0.86, 0.76, 0.54), vec3(0.42, 0.68, 0.94), smoothstep(760.0, 1020.0, p.y)) * (0.92 + 0.14 * plaster);
		// Iconic central double star door on the upper landing (y = 512..780)
		if (abs(p.x) < 165.0 && p.y >= 512.0 && p.y < 785.0)
		{
			vec3 wood = vec3(0.48, 0.28, 0.13) * (0.90 + 0.16 * plaster);
			float frame = smoothstep(142.0, 152.0, abs(p.x)) + smoothstep(760.0, 772.0, p.y);
			float star_d = length(p.xy - vec2(0.0, 650.0));
			float star_glow = 1.0 - smoothstep(32.0, 46.0, star_d);
			wall = mix(wood, vec3(0.88, 0.72, 0.26), saturate(frame * 0.6 + star_glow));
		}
		float sun_shaft = exp(-length((p.xy - vec2(0.0, 760.0)) / vec2(480.0, 360.0)));
		col = wall + vec3(0.24, 0.20, 0.12) * sun_shaft;
	}
	else
	{
		// Vaulted entrance ceiling / bright sunlit atrium ceiling
		float c = smoothstep(0.45, 0.78, noise3(vec3(p.x / 360.0, p.z / 360.0, 23.0)));
		col = p.z < 640.0
			? vec3(0.76, 0.71, 0.58) * (0.92 + 0.12 * c)
			: mix(vec3(0.44, 0.70, 0.95), vec3(0.96, 0.95, 0.90), c * 0.65);
	}

	float warm_glow = 0.88 + 0.18 * exp(-dist / 1600.0);
	float depth_fog = saturate(dist / 4800.0);
	col = mix(col * warm_glow, vec3(0.94, 0.89, 0.78), depth_fog * 0.24);
	float entry_shade = smoothstep(0.0, 95.0, p.z) * 0.18 + 0.82;
	return col * entry_shade;
}

// 3D raycasted Castle Grounds exterior matched to exact SM64 geometry:
// stone porch (z=0..1028), arched grey cobblestone/stone bridge with stone parapets (z=1028..3055, crest +103),
// moat water on both sides, cobblestone courtyard path, emerald lawn, green hills, and dynamic sky.
vec3 castle_outside_diorama(vec3 p, int hit_kind, vec3 lray)
{
	float night = saturate(OUT_NIGHT);
	float rain = saturate(OUT_RAIN);
	vec3 day_sky_top = mix(vec3(0.20, 0.54, 0.94), vec3(0.38, 0.44, 0.52), rain * 0.75);
	vec3 day_sky_hor = mix(vec3(0.68, 0.85, 0.98), vec3(0.54, 0.59, 0.65), rain * 0.75);
	vec3 sky_top = mix(day_sky_top, vec3(0.04, 0.07, 0.16), night);
	vec3 sky_hor = mix(day_sky_hor, vec3(0.10, 0.14, 0.25), night);
	float sunset = saturate((DAY_LIGHT.r - DAY_LIGHT.b) * 1.8) * (1.0 - night * 0.7);
	sky_hor = mix(sky_hor, vec3(0.96, 0.56, 0.30), sunset * 0.65);
	vec3 lit = mix(vec3(1.0, 0.98, 0.94), vec3(0.32, 0.38, 0.56), night) * mix(1.0, 0.72, rain);
	lit *= mix(vec3_splat(1.0), vec3(1.12, 0.86, 0.68), sunset * 0.65);

	vec3 col;
	if (hit_kind == 0 || hit_kind == 4)
	{
		float ax = abs(p.x);
		// Cobblestone pattern matching castle_grounds stone porch and arched stone bridge
		vec2 st_uv = vec2(p.x / 46.0, p.z / 58.0);
		float row_off = mod(floor(st_uv.y), 2.0) * 0.5;
		vec2 st_cell = fract(vec2(st_uv.x + row_off, st_uv.y)) - vec2_splat(0.5);
		float mortar = smoothstep(0.41, 0.49, max(abs(st_cell.x), abs(st_cell.y)));
		float stone_n = noise3(vec3(floor(st_uv.x + row_off) * 0.73, floor(st_uv.y) * 0.91, 4.0));
		float micro = noise3(vec3(p.x / 18.0, p.z / 18.0, 12.0));
		vec3 cobble_stone = mix(vec3(0.55, 0.54, 0.51), vec3(0.71, 0.69, 0.65), stone_n) * (0.90 + 0.18 * micro);
		cobble_stone = mix(cobble_stone, vec3(0.35, 0.34, 0.33), mortar * 0.70);

		if (hit_kind == 4)
		{
			// Raised grey stone bridge parapets (stone masonry blocks along both sides of the arched bridge)
			float blk_z = fract(p.z / 115.0);
			float blk_y = fract(p.y / 48.0);
			float seam = smoothstep(0.44, 0.50, max(abs(blk_z - 0.5), abs(blk_y - 0.5)));
			float btone = noise3(vec3(floor(p.z / 115.0) * 0.61, floor(p.y / 48.0) * 0.83, 9.0));
			vec3 block = mix(vec3(0.62, 0.60, 0.57), vec3(0.78, 0.76, 0.72), btone) * (0.92 + 0.14 * micro);
			col = mix(block, vec3(0.38, 0.37, 0.35), seam * 0.65);
		}
		else if (p.z < 1028.0)
		{
			// Covered stone castle entrance porch
			col = cobble_stone * 0.88;
		}
		else if (p.z < 3055.0)
		{
			if (ax < 300.0)
			{
				// Arched grey stone bridge roadbed
				col = cobble_stone;
			}
			else if (ax < 365.0)
			{
				// Top cap of stone bridge parapets
				col = vec3(0.72, 0.70, 0.66) * (0.90 + 0.18 * micro);
			}
			else
			{
				// Sparkling turquoise-blue castle moat water below both sides of the stone bridge
				float wave = noise3(vec3(p.x / 60.0 + TIME_NOW * 0.35, p.z / 60.0 - TIME_NOW * 0.25, 13.0));
				col = mix(vec3(0.10, 0.40, 0.58), sky_hor, 0.40 + 0.20 * wave);
			}
		}
		else
		{
			// Wide cobblestone courtyard path & lush green Castle Grounds lawn beyond the stone bridge
			float grass_n = noise3(vec3(p.x / 95.0, p.z / 95.0, 6.0)) * 0.65 + noise3(vec3(p.x / 26.0, p.z / 26.0, 15.0)) * 0.35;
			vec3 lawn = mix(vec3(0.18, 0.50, 0.14), vec3(0.32, 0.64, 0.19), grass_n);
			float on_path = 1.0 - smoothstep(260.0, 340.0, ax);
			col = mix(lawn, cobble_stone, on_path);
		}
		col *= lit;
		float fog = saturate(length(p) / 5600.0);
		col = mix(col, sky_hor, fog * 0.48);
	}
	else if (hit_kind == 1)
	{
		// Stone castle porch side walls / portico pillars
		float micro = noise3(vec3(p.z / 30.0, p.y / 30.0, 8.0));
		col = vec3(0.76, 0.73, 0.68) * (0.86 + 0.20 * micro) * lit * 0.85;
	}
	else
	{
		// Distant emerald hills, trees & dynamic sky
		float elev = lray.y;
		float hill_h = 0.048 + 0.042 * sin(lray.x * 3.2 + 0.6) + 0.022 * cos(lray.x * 7.4 - 1.0);
		if (elev < hill_h)
		{
			float foliage = noise3(vec3(lray.x * 26.0, elev * 40.0, 17.0));
			vec3 hill_col = mix(vec3(0.15, 0.42, 0.16), vec3(0.28, 0.56, 0.22), foliage) * lit;
			col = mix(hill_col, sky_hor, 0.32);
		}
		else
		{
			float t = saturate((elev - hill_h) / 0.55);
			col = mix(sky_hor, sky_top, pow(t, 0.72));
			float cl = smoothstep(0.52, 0.80, noise3(vec3(lray.x * 3.2 + TIME_NOW * 0.012, elev * 5.0, 29.0)));
			vec3 cloud_col = mix(vec3(0.98, 0.98, 0.99), vec3(0.22, 0.26, 0.36), night);
			cloud_col = mix(cloud_col, vec3(0.60, 0.64, 0.68), rain * 0.7);
			cloud_col = mix(cloud_col, vec3(1.0, 0.76, 0.54), sunset * 0.65);
			col = mix(col, cloud_col, cl * 0.55 * (1.0 - night * 0.5));
			float sun_dot = saturate(dot(normalize(lray), normalize(vec3(0.28, 0.32, 0.90))));
			col += mix(vec3(1.0, 0.92, 0.74), vec3(1.0, 0.58, 0.24), sunset) * pow(sun_dot, 20.0) * 0.55 * (1.0 - night) * (1.0 - rain * 0.85);
		}
	}
	return col;
}

void main()
{
	vec3 ray = normalize(v_world.xyz - CAMERA);
	bool entering = PORTAL_KIND < 1.5;

	// Portal-local coordinates: x = right through door, y = height above threshold floor, z = depth into portal
	vec3 lcam = entering
		? vec3(CAMERA.x - DOOR_POS.x, CAMERA.y - DOOR_POS.y, DOOR_POS.z - CAMERA.z)
		: vec3(-(CAMERA.x - DOOR_POS.x), CAMERA.y - DOOR_POS.y, CAMERA.z - DOOR_POS.z);
	vec3 lray = entering
		? vec3(ray.x, ray.y, -ray.z)
		: vec3(-ray.x, ray.y, ray.z);
	lray.z = max(lray.z, 0.02);

	float t_hit;
	int hit_kind;

	if (entering)
	{
		// Real Peach's Castle main hall 3D geometry intersection:
		// 1) Floor plane y = 0
		float t_floor = lray.y < -0.002 ? (0.0 - lcam.y) / lray.y : 1e6;
		if (t_floor <= 0.0) t_floor = 1e6;

		// 2) Grand central marble staircase climbing from z=2050 (y=0) to z=2650 (y=512): plane y - k*(z - 2050) = 0
		float stair_k = 512.0 / 600.0;
		float denom_s = lray.y - stair_k * lray.z;
		float t_stair = 1e6;
		if (abs(denom_s) > 0.001)
		{
			float ts = (stair_k * (lcam.z - 2050.0) - lcam.y) / denom_s;
			if (ts > 0.0)
			{
				vec3 ps = lcam + lray * ts;
				if (ps.z >= 2050.0 && ps.z <= 2650.0 && ps.y >= 0.0 && ps.y <= 512.0 && abs(ps.x) <= 560.0)
				{
					t_stair = ts;
				}
			}
		}

		// 3) Entrance vestibule walls (|x|=310, z<640) and main hall walls (|x|=1280)
		float sx = lray.x >= 0.0 ? 1.0 : -1.0;
		float t_wall = 1e6;
		if (abs(lray.x) > 0.002)
		{
			float tv = (310.0 * sx - lcam.x) / lray.x;
			if (tv > 0.0)
			{
				vec3 pv = lcam + lray * tv;
				if (pv.z > 0.0 && pv.z < 640.0 && pv.y >= 0.0 && pv.y <= 430.0)
				{
					t_wall = tv;
				}
			}
			float th = (1280.0 * sx - lcam.x) / lray.x;
			if (th > 0.0 && th < t_wall)
			{
				t_wall = th;
			}
		}

		// 4) Vestibule ceiling (y=420, z<640) and main atrium ceiling (y=1200)
		float t_ceil = 1e6;
		if (lray.y > 0.002)
		{
			float tcv = (420.0 - lcam.y) / lray.y;
			if (tcv > 0.0)
			{
				vec3 pcv = lcam + lray * tcv;
				if (pcv.z > 0.0 && pcv.z < 640.0 && abs(pcv.x) <= 315.0)
				{
					t_ceil = tcv;
				}
			}
			float tch = (1200.0 - lcam.y) / lray.y;
			if (tch > 0.0 && tch < t_ceil)
			{
				t_ceil = tch;
			}
		}

		// 5) Far back gallery wall above the upper landing (z = 3250)
		float t_far = max((3250.0 - lcam.z) / lray.z, 10.0);

		t_hit = t_far;
		hit_kind = 2;
		if (t_wall < t_hit) { t_hit = t_wall; hit_kind = 1; }
		if (t_ceil < t_hit) { t_hit = t_ceil; hit_kind = 3; }
		if (t_stair < t_hit) { t_hit = t_stair; hit_kind = 4; }
		if (t_floor < t_hit) { t_hit = t_floor; hit_kind = 0; }
	}
	else
	{
		// Real Castle Grounds exterior 3D intersection:
		// 1) Ground / porch / arched stone bridge surface (refine intersection with bridge arch y = stone_bridge_y(z))
		float t_ground = 1e6;
		if (lray.y < -0.001)
		{
			float tg = (0.0 - lcam.y) / lray.y;
			if (tg > 0.0)
			{
				t_ground = tg;
			}
		}
		// Check arched stone bridge crest even for nearly-horizontal rays (bridge rises +103 units above doorway floor!)
		float t_bridge = 1e6;
		float z_start = max(lcam.z + 20.0, 1028.0);
		float z_end = 3055.0;
		if (z_start < z_end)
		{
			for (int s = 0; s < 12; s++)
			{
				float f0 = float(s) / 12.0;
				float f1 = float(s + 1) / 12.0;
				float zs0 = mix(z_start, z_end, f0);
				float zs1 = mix(z_start, z_end, f1);
				float ts0 = (zs0 - lcam.z) / lray.z;
				float ts1 = (zs1 - lcam.z) / lray.z;
				if (ts1 <= 0.0) continue;
				vec3 p0 = lcam + lray * max(ts0, 0.0);
				vec3 p1 = lcam + lray * ts1;
				float g0 = p0.y - stone_bridge_y(p0.z);
				float g1 = p1.y - stone_bridge_y(p1.z);
				if (g0 >= 0.0 && g1 <= 0.0)
				{
					float k = g0 / max(g0 - g1, 0.001);
					float th = mix(max(ts0, 0.0), ts1, k);
					vec3 ph = lcam + lray * th;
					if (abs(ph.x) < 365.0)
					{
						t_bridge = th;
						break;
					}
				}
			}
		}

		// 2) Raised stone bridge side parapets (|x| = 295, z = 1028..3055, height +95 above bridge deck)
		float sx = lray.x >= 0.0 ? 1.0 : -1.0;
		float t_para = 1e6;
		if (abs(lray.x) > 0.002)
		{
			float tp = (295.0 * sx - lcam.x) / lray.x;
			if (tp > 0.0)
			{
				vec3 pp = lcam + lray * tp;
				float by = stone_bridge_y(pp.z);
				if (pp.z >= 1028.0 && pp.z <= 3055.0 && pp.y >= by - 5.0 && pp.y <= by + 95.0)
				{
					t_para = tp;
				}
			}
		}

		// 3) Stone castle portico side walls (|x| = 554, z < 1028)
		float t_portico = 1e6;
		if (abs(lray.x) > 0.002)
		{
			float tw = (554.0 * sx - lcam.x) / lray.x;
			if (tw > 0.0)
			{
				vec3 pw = lcam + lray * tw;
				if (pw.z > 0.0 && pw.z < 1028.0 && pw.y >= 0.0 && pw.y <= 890.0)
				{
					t_portico = tw;
				}
			}
		}

		float t_far = max((4800.0 - lcam.z) / lray.z, 10.0);
		t_hit = t_far;
		hit_kind = 2;
		if (t_portico < t_hit) { t_hit = t_portico; hit_kind = 1; }
		if (t_ground < t_hit) { t_hit = t_ground; hit_kind = 0; }
		if (t_bridge < t_hit) { t_hit = t_bridge; hit_kind = 0; }
		if (t_para < t_hit) { t_hit = t_para; hit_kind = 4; }
	}

	vec3 p_local = lcam + lray * max(t_hit, 12.0);
	vec3 col = entering
		? castle_hall_diorama(p_local, hit_kind)
		: castle_outside_diorama(p_local, hit_kind, lray);

	// When a real live capture of the opposite side is available, reproject the exact 3D hit point into the captured view!
	BRANCH
	if (CAP_VALID > 0.5)
	{
		vec3 p_other = entering
			? vec3(-1023.0 + p_local.x, p_local.y, 2202.0 - p_local.z)
			: vec3(-p_local.x, 803.0 + p_local.y, -3155.0 + p_local.z);
		vec3 rel = p_other - CAP_POS;
		vec3 cv = CAP_X * rel.x + CAP_Y * rel.y + CAP_Z * rel.z;
		if (cv.z > 25.0)
		{
			vec2 uv = vec2_splat(0.5) + vec2(0.5, 0.5 * SCREEN_UP) * cv.xy / (cv.z * CAP_TAN * vec2(CAP_ASPECT, 1.0));
			float edge = smoothstep(0.01, 0.09, uv.x) * smoothstep(0.99, 0.91, uv.x)
				* smoothstep(0.01, 0.09, uv.y) * smoothstep(0.99, 0.91, uv.y);
			if (edge > 0.001)
			{
				vec3 cap = texture2D(s_portal, clamp(uv, vec2_splat(0.002), vec2_splat(0.998))).rgb;
				if (!entering)
				{
					vec3 cur_light = mix(vec3(1.0, 0.98, 0.94), vec3(0.32, 0.38, 0.56), saturate(OUT_NIGHT));
					vec3 ratio = clamp(cur_light / max(CAP_LIGHT, vec3_splat(0.18)), vec3_splat(0.35), vec3_splat(1.35));
					cap *= ratio;
				}
				col = mix(col, cap, edge);
			}
		}
	}

	gl_FragColor = vec4(col, 1.0);
}
