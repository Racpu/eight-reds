// The sky: what is set by gfx_bgfx_draw_sky in gfx_bgfx_sky.h, and what its shaders share

#include <bgfx_shader.sh>
#include "scene.sh"
#include "waves.sh"

uniform vec4 u_sky[13];
#define CENTER    u_sky[0].x // How far the middle of the screen is above the horizon of the picture
#define STORM     u_sky[0].y
#define SNOWS     u_sky[0].z
#define SKY_TIME  u_sky[0].w
#define TOP       u_sky[1].rgb
#define NIGHT     u_sky[1].a
#define HORIZON   u_sky[2]     // With the opacity of the new sky
#define CLOUD     u_sky[3]     // With how much of it is clouds
#define HAZE      u_sky[4].rgb
#define BRIGHT    u_sky[4].a
#define TRAVEL    u_sky[5].xy
#define LOW       u_sky[5].z   // Between these heights in the picture the new sky begins
#define HIGH      u_sky[5].w
#define UNDER     u_sky[6].rgb
#define PICTURE   u_sky[6].a   // 1 if the clouds are those of the picture
#define ADDED     u_sky[7].rgb
#define KEPT      u_sky[7].a   // How much stays of the picture
#define DISC      u_sky[8].xyz
#define WARM      u_sky[8].w
#define MOON      u_sky[9].xyz
#define RAINBOW   u_sky[9].w
#define USUAL_TOP     u_sky[10].rgb // These are of the original
#define HORIZON_STYLE u_sky[10].a   // 1 = green/alpine kingdom, 2 = snowy peaks, 3 = desert mesas, 4 = high-altitude cloud sea
#define USUAL_HORIZON u_sky[11]
#define USUAL_CLOUD   u_sky[12]

float puffs(vec2 q, float footprint, float time, int octaves)
{
	float sum = 0.0;
	float size = 0.52;
	float scale = 1.0;
	LOOP
	for (int i = 0; i < octaves; i++)
	{
		sum += size * water_noise(q + vec2_splat(time * 0.012 * scale)).x * saturate(1.6 - footprint * scale * 2.2);
		q = vec2(q.x * 1.62 + q.y * 1.22, q.y * 1.62 - q.x * 1.22) + vec2_splat(17.3);
		scale *= 2.03;
		size *= 0.52;
	}
	return 0.5 + 0.5 * sum;
}

struct SkyLook
{
	vec3 d;
	vec2 q;
	float p;
	float footprint;
	float up;
};
SkyLook look_at_sky(vec2 at)
{
	SkyLook l;
	vec3 view = vec3(at.x * TAN_HALF_FOV * ASPECT, at.y * TAN_HALF_FOV, 1.0);
	l.d = normalize(vec3(dot(view, AXIS_X), dot(view, AXIS_Y), dot(view, AXIS_Z)));
	l.p = CENTER + at.y;
	l.up = max(l.d.y + 0.15, 0.05);
	l.q = l.d.xz / l.up * 1.5 - TRAVEL;
	l.footprint = max(length(dFdx(l.q)), length(dFdy(l.q)));
	return l;
}

// Rain clouds: heavy and dark, with torn lower ones that pass faster
float rain_clouds(SkyLook l, float lit)
{
	float heavy = puffs(l.q * 0.55 + vec2_splat(31.0) - TRAVEL * 0.25, l.footprint * 0.55, SKY_TIME, 5);
	float torn = smoothstep(0.50, 0.70, puffs(l.q * 1.5 - TRAVEL * 0.9 + vec2_splat(70.0), l.footprint * 1.5, SKY_TIME, 4));
	float dark = mix(0.62, 0.15, smoothstep(0.30, 0.68, heavy)) + 0.16 * (lit - 0.5);
	return mix(dark, dark * 0.55 + 0.03, 0.75 * torn);
}

// Smooth physical spectral color for rainbow band t in [0..1] (violet -> blue -> cyan -> green -> yellow -> orange -> red)
vec3 rainbow_spectrum(float t)
{
	vec3 r = vec3(
		smoothstep(0.50, 0.84, t) + 0.35 * (1.0 - smoothstep(0.0, 0.22, t)),
		smoothstep(0.16, 0.50, t) * (1.0 - smoothstep(0.76, 1.0, t)),
		(1.0 - smoothstep(0.32, 0.64, t)) * smoothstep(0.0, 0.14, t)
	);
	return saturate(r);
}

// Physically placed primary (42 deg) and faint inverted secondary (51 deg) rainbow opposite the sun
vec3 rainbow_at(vec3 d, vec3 sun_dir, float strength)
{
	if (strength <= 0.005 || d.y <= 0.01)
	{
		return vec3_splat(0.0);
	}
	vec3 anti = normalize(vec3(-sun_dir.x, -min(max(sun_dir.y, 0.05), 0.26), -sun_dir.z));
	float ang = acos(clamp(dot(d, anti), -1.0, 1.0));
	// Primary arch (40.0..43.4 deg)
	float t1 = (ang - 0.698) / 0.058;
	float m1 = smoothstep(0.0, 0.28, t1) * (1.0 - smoothstep(0.72, 1.0, t1));
	vec3 bow1 = rainbow_spectrum(saturate(t1)) * m1 * 0.26;
	// Subtle bright supernumerary mist glow just inside the primary arch
	float inner = smoothstep(0.56, 0.695, ang) * (1.0 - smoothstep(0.695, 0.725, ang)) * 0.032;
	// Faint secondary inverted arch (49.8..53.4 deg)
	float t2 = 1.0 - (ang - 0.869) / 0.062;
	float m2 = smoothstep(0.0, 0.28, t2) * (1.0 - smoothstep(0.72, 1.0, t2));
	vec3 bow2 = rainbow_spectrum(saturate(t2)) * m2 * 0.085;
	float horizon_fade = smoothstep(0.02, 0.22, d.y);
	return (bow1 + bow2 + vec3_splat(inner)) * horizon_fade * strength;
}

// Ridged multi-octave 1D mountain profile around the horizon (periodic in azimuth via sin/cos)
float ridge_height(vec2 dir, float freq, float phase, float sharpness)
{
	vec2 p = dir * freq + vec2(phase, phase * 0.73);
	float n1 = 1.0 - abs(water_noise(p).x);
	float n2 = 1.0 - abs(water_noise(p * 2.13 + vec2(4.7, -3.1)).x);
	float n3 = 1.0 - abs(water_noise(p * 4.47 + vec2(-8.2, 6.4)).x);
	float h = pow(saturate(n1), sharpness) * 0.58 + pow(saturate(n2), sharpness) * 0.28 + n3 * 0.14;
	return saturate(h);
}

// "The World Beyond": layered distant mountain ranges, alpine peaks, desert mesas & moving high-altitude cloud sea
vec4 distant_vista(SkyLook l, vec3 sun_dir, vec3 horizon_col, float night, float warm, float storm)
{
	if (HORIZON_STYLE < 0.5)
	{
		return vec4_splat(0.0);
	}
	vec2 hdir = normalize(l.d.xz + vec2_splat(1e-5));
	float el = l.d.y;
	vec3 mist_col = mix(horizon_col, HAZE * mix(0.82, 0.96, SNOWS), saturate(0.32 + 0.55 * storm));
	vec3 sun_tint = mix(vec3(1.0, 0.96, 0.88), vec3(1.0, 0.66, 0.34), warm);
	float sun_dot = saturate(dot(hdir, normalize(sun_dir.xz + vec2_splat(1e-5))));

	// Style 4: High-altitude moving sea of volumetric clouds below the level (WF, TTM, RR, Wing Cap)
	if (HORIZON_STYLE > 3.5)
	{
		vec4 out_col = vec4_splat(0.0);
		// Faint distant alpine spires piercing the cloud deck right at the horizon
		if (el > -0.06 && el < 0.14)
		{
			vec2 pdir = normalize(hdir + CAMERA.xz * 0.000004);
			float h_spire = -0.02 + 0.115 * ridge_height(pdir, 2.35, 11.4, 1.85);
			float mask = 1.0 - smoothstep(h_spire - 0.004, h_spire + 0.004, el);
			if (mask > 0.001)
			{
				vec2 eps = vec2(-hdir.y, hdir.x) * 0.014;
				float slope = (ridge_height(normalize(pdir + eps), 2.35, 11.4, 1.85) - ridge_height(normalize(pdir - eps), 2.35, 11.4, 1.85)) * 18.0;
				float lit = saturate(0.45 + 0.45 * slope * dot(eps / 0.014, normalize(sun_dir.xz + vec2_splat(1e-5))) + 0.25 * sun_dot);
				vec3 rock = mix(vec3(0.32, 0.38, 0.54), vec3(0.76, 0.82, 0.92), smoothstep(0.035, 0.09, el)) * mix(1.0, 0.32, night);
				rock *= mix(vec3(0.62, 0.70, 0.88), sun_tint, lit);
				vec3 col = mix(rock, mist_col, saturate(0.58 + 0.32 * storm));
				out_col = vec4(col, mask * 0.82);
			}
		}
		// Moving sunlit valley cloud sea filling the expanse below the floating island
		if (el < 0.045)
		{
			float below = smoothstep(0.045, -0.055, el);
			float depth_denom = max(-el + 0.085, 0.075);
			vec2 cq = l.d.xz / depth_denom * 0.85 - TRAVEL * 1.35 + CAMERA.xz * 0.00005;
			float c1 = puffs(cq * 0.65, 0.02, SKY_TIME * 1.1, 4);
			float c2 = puffs(cq * 1.45 + vec2(12.4, -7.8) - TRAVEL * 0.4, 0.03, SKY_TIME * 1.3, 3);
			float billow = saturate(c1 * 0.65 + c2 * 0.45);
			float lit = smoothstep(0.28, 0.86, billow);
			vec3 cloud_shadow = mix(mix(vec3(0.50, 0.62, 0.82), vec3(0.42, 0.30, 0.48), warm), vec3(0.08, 0.12, 0.24), night);
			vec3 cloud_top = mix(mix(vec3(0.96, 0.98, 1.0), vec3(1.0, 0.78, 0.54), warm), vec3(0.36, 0.44, 0.62), night);
			vec3 sea_col = mix(cloud_shadow, cloud_top, lit);
			sea_col += sun_tint * (0.20 * pow(sun_dot, 5.0) * (1.0 - night) * (1.0 - storm) * lit);
			sea_col = mix(sea_col, mist_col, saturate(smoothstep(-0.24, 0.03, el) * 0.68 + 0.35 * storm));
			float sea_a = below * smoothstep(0.18, 0.62, billow + 0.28 * below);
			out_col.rgb = mix(out_col.rgb, sea_col, sea_a);
			out_col.a = max(out_col.a, sea_a * 0.92);
		}
		return out_col;
	}

	// Styles 1..3: Multi-layer distant 3D-shaded mountain ranges framing the horizon
	if (el < -0.055 || el > 0.21)
	{
		return vec4_splat(0.0);
	}
	bool is_snow = HORIZON_STYLE > 1.5 && HORIZON_STYLE < 2.5;
	bool is_desert = HORIZON_STYLE > 2.5;
	vec3 col = vec3_splat(0.0);
	float alpha = 0.0;
	vec2 tang = vec2(-hdir.y, hdir.x);
	float side_sun = dot(tang, normalize(sun_dir.xz + vec2_splat(1e-5)));

	// 3 layers: 0 = far towering alpine range, 1 = mid ridges, 2 = lower forested foothills / canyon bluffs
	for (int layer = 0; layer < 3; layer++)
	{
		float lf = float(layer);
		float parallax = (layer == 0 ? 0.000003 : layer == 1 ? 0.000007 : 0.000013);
		vec2 pdir = normalize(hdir + CAMERA.xz * parallax);
		float freq = layer == 0 ? (is_snow ? 2.6 : is_desert ? 2.1 : 2.3)
		           : layer == 1 ? (is_snow ? 3.8 : is_desert ? 3.4 : 3.6)
		           : (is_snow ? 5.2 : is_desert ? 4.8 : 5.0);
		float phase = layer == 0 ? 3.7 : layer == 1 ? 19.2 : 41.5;
		float sharp = is_snow ? 1.85 : is_desert ? 1.15 : (layer == 0 ? 1.60 : 1.15);
		float raw_h = ridge_height(pdir, freq, phase, sharp);
		if (is_desert)
		{
			// Terraced flat-top sandstone mesas & dunes
			raw_h = mix(raw_h, floor(raw_h * 3.5 + 0.35) / 3.5, layer == 2 ? 0.45 : 0.28);
		}
		float base_el = layer == 0 ? 0.008 : layer == 1 ? -0.004 : -0.014;
		float amp = layer == 0 ? (is_snow ? 0.165 : is_desert ? 0.115 : 0.135)
		          : layer == 1 ? (is_snow ? 0.115 : is_desert ? 0.080 : 0.088)
		          : (is_snow ? 0.068 : is_desert ? 0.050 : 0.052);
		float h = base_el + amp * raw_h;
		float mask = 1.0 - smoothstep(h - 0.0028, h + 0.0028, el);
		if (mask > 0.001)
		{
			vec2 eps = tang * 0.012;
			float h_r = ridge_height(normalize(pdir + eps), freq, phase, sharp);
			float h_l = ridge_height(normalize(pdir - eps), freq, phase, sharp);
			float slope = clamp((h_r - h_l) * 14.0, -1.0, 1.0);
			float lit = saturate(0.46 + 0.44 * slope * side_sun + 0.20 * sun_dot);
			float peak_frac = saturate((el - base_el) / max(amp, 0.01));

			vec3 mat_col;
			if (is_snow)
			{
				vec3 glacier = vec3(0.34, 0.46, 0.66);
				vec3 snow_cap = vec3(0.90, 0.94, 0.99);
				mat_col = mix(glacier, snow_cap, smoothstep(0.24, 0.68, peak_frac + 0.22 * lit));
			}
			else if (is_desert)
			{
				vec3 ochre = vec3(0.76, 0.50, 0.28);
				vec3 sand = vec3(0.90, 0.72, 0.44);
				float strata = 0.5 + 0.5 * sin(peak_frac * 22.0 + lf * 2.0);
				mat_col = mix(ochre, sand, 0.35 + 0.35 * strata + 0.20 * peak_frac);
			}
			else
			{
				vec3 forest = layer == 2 ? vec3(0.16, 0.38, 0.18) : vec3(0.20, 0.36, 0.28);
				vec3 alpine = vec3(0.36, 0.42, 0.54);
				vec3 snow_tip = vec3(0.88, 0.92, 0.98);
				mat_col = mix(forest, alpine, smoothstep(0.30, 0.72, peak_frac));
				if (layer == 0)
				{
					mat_col = mix(mat_col, snow_tip, smoothstep(0.68, 0.90, peak_frac));
				}
			}

			vec3 shadow_side = mix(vec3(0.46, 0.56, 0.78), vec3(0.46, 0.30, 0.48), warm);
			vec3 light_side = mix(vec3(1.05, 1.02, 0.96), vec3(1.12, 0.76, 0.48), warm);
			mat_col *= mix(shadow_side, light_side, lit) * mix(1.0, 0.22, night);
			// Golden/silver atmospheric rim along ridge crest near sun
			float ridge_rim = smoothstep(h - 0.014, h, el) * pow(sun_dot, 4.0) * (1.0 - storm);
			mat_col += sun_tint * ridge_rim * (0.28 + 0.28 * warm) * (1.0 - night);

			// Atmospheric perspective: distant layers dissolve gently into horizon haze
			float aerial = (layer == 0 ? 0.62 : layer == 1 ? 0.40 : 0.20) + 0.22 * (1.0 - peak_frac) + 0.32 * storm;
			mat_col = mix(mat_col, mist_col, saturate(aerial));

			// Soft fade at the very bottom below the horizon so mountains blend into the sea/terrain edge
			float bottom_fade = smoothstep(-0.050, -0.008, el);
			float layer_a = mask * bottom_fade;
			col = mix(col, mat_col, layer_a);
			alpha = max(alpha, layer_a);
		}
	}
	return vec4(col, alpha);
}

// The rain hides what is far away
vec4 usual_sky(vec2 at, vec3 top, vec4 horizon, vec4 cloud)
{
	SkyLook l = look_at_sky(at);
	float hidden = STORM * (1.0 - 0.8 * SNOWS);
	float edge = smoothstep(LOW * (1.0 - hidden), mix(HIGH, 0.16, hidden), l.p);
	float toward = saturate(dot(l.d, SUN));
	vec4 result = vec4_splat(0.0);
	BRANCH
	if (edge > 0.0)
	{
		vec3 c = mix(horizon.rgb, top, smoothstep(0.0, 1.0, saturate(l.p / 4.0 + 0.05)));
		float clear = 1.0 - STORM;
		c += clear * vec3(1.0, 0.95, 0.82) * (smoothstep(0.9990, 0.9996, toward) + 0.55 * pow(toward, 420.0) + 0.16 * pow(toward, 24.0));
		c = min(c, vec3_splat(1.0));
		c = mix(c, HAZE * 0.75, 0.85 * STORM);
		float alpha = max(horizon.a, STORM);

		// Separate clouds that can also clear away completely into a crisp cloudless sky
		float cover = 0.0;
		BRANCH
		if (cloud.a > 0.001 || STORM > 0.001)
		{
			float n = puffs(l.q, l.footprint, SKY_TIME, 6);
			float toward_sun = puffs(l.q + SUN.xz * 0.16, l.footprint, SKY_TIME, 4);
			float limit = mix(0.76 - 0.38 * cloud.a, 0.12, STORM);
			cover = smoothstep(limit, limit + mix(0.10, 0.30, STORM), n) * mix(smoothstep(0.0, 0.22, cloud.a), 1.0, STORM);
			float lit = saturate(0.62 + (n - toward_sun) * 2.6);
			float thick = smoothstep(limit + 0.08, limit + 0.34, n);
			vec3 white = mix(cloud.rgb * vec3(0.66, 0.74, 0.88), cloud.rgb, lit) * (1.0 - 0.08 * thick);
			white += vec3_splat(clear * 0.20 * pow(toward, 9.0) * (1.0 - thick));
			float dark = 0.4;
			BRANCH
			if (STORM > 0.05)
			{
				dark = rain_clouds(l, lit);
			}
			vec3 rain = mix(vec3(0.90, 0.97, 1.10) * dark, vec3(0.70, 0.73, 0.82) + vec3_splat(0.45 * (dark - 0.35)), SNOWS);
			float distant = 1.0 - smoothstep(0.10, 0.42, l.up);
			rain = mix(rain, HAZE * mix(0.72, 0.95, SNOWS), 0.6 * distant);
			vec3 color = mix(white, rain, smoothstep(0.05, 0.75, STORM));
			cover *= mix(1.0 - 0.45 * distant, 1.0, STORM);
			c = mix(c, color, cover);
		}
		float bow_alpha = 0.0;
		BRANCH
		if (RAINBOW > 0.005 && l.d.y > 0.01)
		{
			vec3 bow = rainbow_at(l.d, SUN, RAINBOW * (1.0 - 0.60 * cover));
			c += bow;
			bow_alpha = max(bow.r, max(bow.g, bow.b));
		}
		alpha = max(alpha, max(cover * max(step(0.001, cloud.a), STORM), bow_alpha)) * edge;
		result = vec4(saturate(c) * alpha, alpha);
	}
	BRANCH
	if (HORIZON_STYLE > 0.5)
	{
		vec4 vista = distant_vista(l, SUN, horizon.rgb, 0.0, 0.0, STORM);
		if (vista.a > 0.001)
		{
			result.rgb = result.rgb * (1.0 - vista.a) + vista.rgb * vista.a;
			result.a = result.a * (1.0 - vista.a) + vista.a;
		}
	}
	return result;
}

// Near the horizon things keep their place in the picture, which doesn't move quite like the rest
vec3 beside(SkyLook l, vec3 body)
{
	float low = 1.0 - smoothstep(0.30, 0.55, body.y);
	return normalize(vec3(l.d.x, mix(l.d.y, l.p * TAN_HALF_FOV * length(l.d.xz), low), l.d.z));
}

// Multi-colored twinkling stars on the sides of a cube
vec3 stars(vec3 d, float time, float pixel)
{
	vec3 a = abs(d);
	vec2 q = a.y > a.x && a.y > a.z ? d.xz / a.y : a.x > a.z ? d.yz / a.x + vec2_splat(7.0) : d.xy / a.z + vec2_splat(15.0);
	vec3 sum = vec3_splat(0.0);
	for (int i = 0; i < 2; i++)
	{
		bool large = i == 0;
		vec2 p = q * (large ? 26.0 : 58.0);
		vec2 cell = floor(p);
		float chance = water_hash(cell + vec2_splat(3.0));
		float size = water_hash(cell + vec2_splat(91.0));
		float temp = water_hash(cell + vec2_splat(131.0));
		vec2 at = vec2_splat(0.2) + 0.6 * vec2(water_hash(cell + vec2_splat(17.0)), water_hash(cell + vec2_splat(47.0)));
		float width = max((large ? 0.045 : 0.058) * (0.7 + 0.6 * size), pixel * (large ? 20.0 : 42.0));
		float twinkle = 0.68 + 0.32 * sin(time * (1.8 + 3.6 * size) + size * 40.0);
		float mask = step(large ? 0.60 : 0.52, chance) * (1.0 - smoothstep(0.0, width, length(p - cell - at))) * (large ? 0.48 + 0.65 * size : 0.36) * twinkle;
		// Realistic star temperatures: cool blue-white, pure silver, and warm pale gold
		vec3 tint = temp < 0.33 ? vec3(0.74, 0.86, 1.0) : temp < 0.72 ? vec3(0.95, 0.97, 1.0) : vec3(1.0, 0.90, 0.74);
		sum += tint * mask;
	}
	return sum;
}

// Subtle cosmic Milky Way band arching diagonally across clear night skies
vec3 milky_way(vec3 d)
{
	vec3 axis = normalize(vec3(0.42, 0.64, -0.64));
	vec3 u_dir = normalize(cross(vec3(0.0, 1.0, 0.0), axis));
	vec3 v_dir = cross(axis, u_dir);
	float band = abs(dot(d, axis));
	float core = exp(-band * band * 26.0);
	if (core < 0.01)
	{
		return vec3_splat(0.0);
	}
	vec2 uv = vec2(dot(d, u_dir), dot(d, v_dir)) * 3.8;
	float cloud = 0.5 + 0.5 * water_noise(uv + vec2(2.3, 1.7)).x;
	float detail = 0.5 + 0.5 * water_noise(uv * 2.7 - vec2(4.1, 3.2)).x;
	float rift = smoothstep(0.32, 0.78, 0.5 + 0.5 * water_noise(uv * 2.1 + vec2(0.0, band * 5.0)).x);
	float glow = core * (0.42 + 0.58 * cloud) * (0.65 + 0.35 * detail) * (1.0 - 0.45 * rift * exp(-band * band * 85.0));
	return mix(vec3(0.16, 0.22, 0.38), vec3(0.34, 0.40, 0.58), detail) * glow * 0.48;
}

// Occasional graceful shooting star streaking across the night sky
vec3 shooting_star(vec3 d, float time, float pixel)
{
	float period = 11.0;
	float slot = floor(time / period);
	float age = fract(time / period) * period;
	if (age > 0.95 || d.y < 0.10)
	{
		return vec3_splat(0.0);
	}
	float h1 = water_hash(vec2(slot, 13.7));
	float h2 = water_hash(vec2(slot, 41.3));
	float h3 = water_hash(vec2(slot, 79.1));
	if (h3 < 0.22)
	{
		return vec3_splat(0.0);
	}
	float az = h1 * 6.2831853;
	float el = 0.34 + 0.42 * h2;
	vec3 start_dir = normalize(vec3(cos(az) * cos(el), sin(el), sin(az) * cos(el)));
	vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), start_dir));
	vec3 down = normalize(cross(right, start_dir));
	vec3 travel = normalize(right * (h3 > 0.6 ? 0.82 : -0.82) - down * 0.57);
	float progress = age / 0.95;
	vec3 head = normalize(start_dir + travel * (progress * 0.42));
	vec3 tail = normalize(start_dir + travel * max(progress * 0.42 - 0.11, 0.0));
	vec3 seg = head - tail;
	float seg_len = max(length(seg), 0.001);
	vec3 seg_dir = seg / seg_len;
	float proj = clamp(dot(d - tail, seg_dir), 0.0, seg_len);
	vec3 closest = tail + seg_dir * proj;
	float dist = length(d - closest);
	float frac = proj / seg_len;
	float env = sin(progress * 3.14159265);
	float thick = max(0.0022 * (0.35 + 0.65 * frac), pixel * 1.4);
	float streak = (1.0 - smoothstep(0.0, thick, dist)) * frac * frac * env;
	float tip = (1.0 - smoothstep(0.0, thick * 2.2, length(d - head))) * env;
	return mix(vec3(0.76, 0.88, 1.0), vec3(1.0, 0.98, 0.90), frac) * (streak * 1.35 + tip * 0.95);
}

// The moon and how much of the sky it covers
vec4 moon_at(vec3 d, vec3 moon, float pixel)
{
	vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), moon));
	vec3 up = cross(moon, right);
	vec2 q = vec2(dot(d, right), dot(d, up)) / 0.044;
	float r = length(q);
	float soft = pixel / 0.044;
	float seas = smoothstep(-0.15, 0.45, water_noise(q * 1.5 + vec2_splat(4.3)).x + 0.45 * water_noise(q * 3.7 + vec2_splat(9.0)).x);
	float craters = 0.06 * water_noise(q * 8.0).x;
	float ball = 0.80 + 0.20 * sqrt(max(1.0 - r * r, 0.0));
	return vec4(vec3(1.0, 0.98, 0.90) * (ball - 0.20 * seas + craters), dot(d, moon) < 0.0 ? 0.0 : 1.0 - smoothstep(1.0 - soft, 1.0 + soft, r));
}

// By any time of day. Where the picture has clouds all around, "behind" is its color.
vec4 day_sky(vec2 at, vec3 behind)
{
	SkyLook l = look_at_sky(at);
	float pixel = length(fwidth(l.d));
	vec2 level = normalize(l.d.xz + vec2_splat(0.0001));
	vec2 sea = level / max(0.012 - l.p * TAN_HALF_FOV, 0.012) * 9.0;
	float fine = max(length(dFdx(sea)), length(dFdy(sea)));

	float hidden = STORM;
	float clear = 1.0 - STORM;
	float edge = smoothstep(LOW * (1.0 - hidden), mix(HIGH, 0.16, hidden), l.p);
	vec3 to_sun = beside(l, DISC);
	vec3 to_moon = beside(l, MOON);
	float sun = saturate(dot(to_sun, DISC));
	float moon = saturate(dot(to_moon, MOON));
	float above = smoothstep(-0.004, 0.004, l.p);

	// Lights in the sky, behind the clouds
	vec3 sun_color = mix(vec3(1.0, 0.95, 0.82), vec3(1.0, 0.78, 0.42), WARM);
	vec3 shining = sun_color * (smoothstep(0.9990 - 0.0006 * WARM, 0.9996 - 0.0006 * WARM, sun) + (0.55 + 0.2 * WARM) * pow(sun, 420.0) + (0.16 + 0.22 * WARM) * pow(sun, 24.0));
	shining *= smoothstep(-0.12, 0.0, DISC.y);
	// By day there is no need to look for the moon and the stars
	vec4 m = vec4_splat(0.0);
	BRANCH
	if (NIGHT > 0.0 && moon > 0.99)
	{
		m = moon_at(to_moon, MOON, pixel);
	}
	vec3 moonlight = vec3(0.55, 0.68, 1.0) * (0.28 * pow(moon, 260.0) + 0.13 * pow(moon, 22.0)) * NIGHT * smoothstep(-0.12, 0.10, MOON.y);

	float height = saturate(l.p / 4.0 + 0.05);
	vec3 c = mix(HORIZON.rgb, TOP, smoothstep(0.0, mix(1.0, 0.75, WARM), height));
	// The sunset is on one side
	float side = dot(level, normalize(DISC.xz));
	c = mix(c, mix(c, TOP * 1.25 + vec3_splat(0.10), 0.65 * (1.0 - smoothstep(-0.9, 0.35, side))), WARM);
	BRANCH
	if (NIGHT * clear > 0.0 && l.p > 0.05)
	{
		float sky_vis = NIGHT * clear * smoothstep(0.05, 0.5, l.p) * (1.0 - m.a);
		c += sky_vis * (stars(l.d, SKY_TIME, pixel) + milky_way(l.d) + shooting_star(l.d, SKY_TIME, pixel));
	}
	c += clear * (shining + moonlight);
	c = mix(c, m.rgb, m.a * NIGHT * clear);
	c = min(c, vec3_splat(1.0));
	vec3 at_edges = clear * (0.30 * pow(sun, 9.0) * sun_color * (1.0 - NIGHT) + 0.55 * pow(moon, 14.0) * vec3(0.75, 0.85, 1.0) * NIGHT);
	if (PICTURE > 0.0)
	{
		// There is no ground, only more sky. Its clouds are where the picture isn't blue.
		c = mix(c, UNDER, 0.55 * (1.0 - smoothstep(-3.5, 0.0, l.p)));
		float white = smoothstep(0.16, 0.90, behind.r);
		float lit = smoothstep(0.20, 1.0, behind.r);
		vec3 color = mix(UNDER, CLOUD.rgb, lit * lit * (0.72 + 0.28 * smoothstep(-0.6, 0.8, side) * WARM + 0.28 * (1.0 - WARM)));
		color += (1.0 - 0.6 * lit) * at_edges;
		c = mix(c, min(color, vec3_splat(1.0)), white * mix(0.95, 0.80, NIGHT) * (1.0 - edge)); // The new ones are above
	}
	c = mix(c, HAZE * 0.75, 0.85 * STORM);

	BRANCH
	if ((CLOUD.a > 0.001 || STORM > 0.001) && edge > 0.0)
	{
		float n = puffs(l.q, l.footprint, SKY_TIME, 6);
		vec3 from = normalize(vec3(SUN.x, 0.0, SUN.z) + vec3_splat(0.0001));
		float toward_sun = puffs(l.q + from.xz * 0.11, l.footprint, SKY_TIME, 4);
		float limit = mix(0.76 - 0.38 * CLOUD.a, 0.12, STORM);
		float cover = smoothstep(limit, limit + mix(0.10, 0.30, STORM), n) * mix(smoothstep(0.0, 0.22, CLOUD.a), 1.0, STORM);
		float lit = saturate(0.62 + (n - toward_sun) * 2.6);
		float thick = smoothstep(limit + 0.08, limit + 0.34, n);
		vec3 white = mix(UNDER, CLOUD.rgb, lit) * (1.0 - 0.08 * thick);
		white += (1.0 - thick) * clear * (0.20 * pow(sun, 9.0) * sun_color * (1.0 - NIGHT) + 0.55 * pow(moon, 14.0) * vec3(0.75, 0.85, 1.0) * NIGHT);
		float dark = 0.4;
		BRANCH
		if (STORM > 0.05)
		{
			dark = rain_clouds(l, lit);
		}
		float distant = 1.0 - smoothstep(0.10, 0.42, l.up);
		vec3 rain = mix(vec3(0.90, 0.97, 1.10) * dark * mix(BRIGHT, BRIGHT * 0.85, NIGHT), HAZE * 0.72, 0.6 * distant);
		vec3 color = mix(white, rain, smoothstep(0.05, 0.75, STORM));
		cover *= mix(1.0 - 0.45 * distant, 1.0, STORM) * (PICTURE > 0.0 ? edge : 1.0);
		c = mix(c, color, cover * mix(1.0, 0.86, NIGHT * clear));
		BRANCH
		if (RAINBOW > 0.005 && l.d.y > 0.01)
		{
			c += rainbow_at(l.d, DISC, RAINBOW * (1.0 - 0.58 * cover));
		}
	}
	else if (RAINBOW > 0.005 && l.d.y > 0.01)
	{
		c += rainbow_at(l.d, DISC, RAINBOW);
	}

	vec4 result = vec4(saturate(c), 1.0);
	if (PICTURE <= 0.0)
	{
		// Below, the picture stays and only changes its color
		vec3 below = ADDED + clear * above * (shining + moonlight) * smoothstep(0.0, 0.05, l.p + 0.05);
		if (l.p < 0.0 && clear > 0.0)
		{
			// The light of the sun or the moon on the sea
			float waves = water_noise(sea + vec2_splat(SKY_TIME * 0.25)).x + 0.7 * water_noise(sea.yx * 2.3 - vec2_splat(SKY_TIME * 0.4 - 7.0)).x;
			float ripples = mix(0.35, smoothstep(0.10, 0.75, waves), saturate(1.4 - fine));
			float under_sun = pow(saturate(dot(level, normalize(DISC.xz))), 90.0) * WARM;
			float under_moon = pow(saturate(dot(level, normalize(MOON.xz))), 130.0) * NIGHT * smoothstep(-0.1, 0.1, MOON.y);
			below += clear * (0.25 + 0.75 * ripples) * (0.75 * under_sun * vec3(1.0, 0.62, 0.28) + 0.42 * under_moon * vec3(0.62, 0.74, 1.0));
		}
		result = vec4(saturate(c) * edge + below * (1.0 - edge), 1.0 - (1.0 - edge) * KEPT);
	}
	BRANCH
	if (HORIZON_STYLE > 0.5)
	{
		vec4 vista = distant_vista(l, DISC, HORIZON.rgb, NIGHT, WARM, STORM);
		if (vista.a > 0.001)
		{
			result.rgb = result.rgb * (1.0 - vista.a) + vista.rgb * vista.a;
			result.a = result.a * (1.0 - vista.a) + vista.a;
		}
	}
	return result;
}
