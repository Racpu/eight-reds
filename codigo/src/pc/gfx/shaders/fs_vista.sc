$input v_world, v_direction, v_facing, v_leaf, v_light

#include <bgfx_shader.sh>
#include "scene.sh"
#include "waves.sh"

// Exact live atmospheric uniforms passed directly from gfx_bgfx_draw_sky():
// [0]: sky_horizon.rgb + night (0..1)
// [1]: sky_top.rgb     + storm (0..1)
// [2]: sky_under.rgb   + warm  (exact shadow/cloud-underside color + sunrise/sunset 0..1)
// [3]: haze_col.rgb    + snows (0..1)
// [4]: sun_disc.xyz    + bright (solar disc direction + sky brightness)
// [5]: wetness, cloud_cover, sky_time, biome
// [6]: (has_3d_sea ? seaY : sky_center), clip_lp, shoreline_mist, has_3d_sea
// [7]: exact fs_final.sc level haze color (rgb) + level haze_density (a)
uniform vec4 u_vista[8];

// Smooth 3-octave FBM noise in [0..1] for organic terrain, rock strata, forests & valley mist
float vista_fbm(vec2 p)
{
	float a = 0.5 + 0.5 * water_noise(p).x;
	float b = 0.5 + 0.5 * water_noise(p * 2.13 + vec2(11.7, 5.3)).x;
	float c = 0.5 + 0.5 * water_noise(p * 4.41 - vec2(7.1, 19.4)).x;
	return a * 0.55 + b * 0.30 + c * 0.15;
}

void main()
{
	vec3 world = v_world.xyz;
	int part = int(v_world.w + 0.5);
	vec3 lp = v_direction.xyz;
	float dist = v_direction.w;
	vec3 n = normalize(v_facing.xyz);
	int kind = (v_facing.w > 11.5) ? int(floor(v_facing.w + 0.02)) : int(v_facing.w + 0.5);
	// === REAL DYNAMIC SHADOW MAP OUTPUT FOR 3D BIRDS (kind == 14) & BATS (kind == 15) ===
	if (kind >= 14 && kind < 16)
	{
		gl_FragColor = vec4(v_leaf.x, v_leaf.y, v_leaf.z, 1.0);
		return;
	}
	int variant = (v_facing.w > 11.5 && v_facing.w < 12.9) ? int(floor((v_facing.w - 12.0) * 10.0 + 0.5)) : 0;
	vec3 primary = v_leaf.rgb;
	float extra = v_leaf.a;
	vec3 accent = v_light.rgb;

	vec3 sky_horizon = u_vista[0].rgb;
	float night      = u_vista[0].a;
	vec3 sky_top     = u_vista[1].rgb;
	float storm      = u_vista[1].a;
	vec3 sky_under   = u_vista[2].rgb;
	float warm       = u_vista[2].a;
	vec3 haze_col    = u_vista[3].rgb;
	float snows      = u_vista[3].a;
	vec3 sun_disc    = normalize(u_vista[4].xyz + vec3(0.0, 1e-4, 0.0));
	float bright     = u_vista[4].a;
	float wetness    = u_vista[5].x;
	float cloud_cov  = u_vista[5].y;
	float sky_time   = u_vista[5].z;
	float biome_id   = u_vista[5].w;
	float winter_env = max(snows, (biome_id > 3.5 && biome_id < 4.5) ? 0.85 : 0.0);

	float sea_or_ctr = u_vista[6].x;
	float clip_lp    = u_vista[6].y;
	float shore_mist = u_vista[6].z;
	float has_3d_sea = u_vista[6].w;

	// === HIGH-DEFINITION OPTICAL IRIDESCENT SOAP / WATER BUBBLE (kind == 20) ===
	if (kind == 20)
	{
		bool is_front = (primary.x > 0.5);
		vec3 view_b = normalize(CAMERA - world);
		vec3 sp = normalize(lp + vec3(0.0, 1e-5, 0.0));

		// Per-pixel liquid capillary micro-ripples (adds crisp animated optical shimmer across reflections!)
		float rip_t = sky_time * 1.65 + extra * 3.1;
		vec3 rip_g = vec3(
			cos(sp.x * 9.5 + sp.y * 5.2 + rip_t) * sin(sp.z * 7.8 - rip_t * 0.7),
			sin(sp.y * 10.2 - rip_t * 1.1) * cos(sp.x * 6.4 + sp.z * 6.8),
			cos(sp.z * 9.2 + sp.y * 4.8 - rip_t * 0.85) * sin(sp.x * 7.4 + rip_t * 0.6)
		);
		vec3 nb_raw = is_front ? n : -n;
		vec3 nb = normalize(nb_raw + (rip_g - nb_raw * dot(rip_g, nb_raw)) * 0.042);

		float ndv = saturate(dot(nb, view_b));
		float ndv_geo = saturate(dot(nb_raw, view_b));
		float fresnel = pow(1.0 - ndv, 2.35);
		float rim_sharp = pow(1.0 - ndv_geo, 4.8);
		float rim_razor = pow(1.0 - ndv_geo, 8.5);

		// True 3D spherical domain-warped soap-film fluid currents (zero equatorial stretching!)
		vec2 uv_a = vec2(atan2(sp.z, sp.x) * 1.45, sp.y * 2.4 - sky_time * 0.24);
		float warp_x = vista_fbm(sp.xy * 2.8 + vec2(sky_time * 0.18, extra * 1.9));
		float warp_y = vista_fbm(sp.yz * 2.8 - vec2(sky_time * 0.15, extra * 2.7));
		float film_flow = vista_fbm(uv_a + vec2(warp_x * 1.35, warp_y * 1.35))
			+ 0.35 * vista_fbm(sp.xz * 4.6 + vec2(sp.y * 3.8 - sky_time * 0.42, extra * 3.3));
		// Fine swirling soap-film thickness ripples -> crisp multi-order rainbow interference fringes!
		float thickness = 1.35 + 2.15 * film_flow + 0.22 * sin(sp.y * 11.0 - sky_time * 2.1 + warp_x * 5.0);
		float opd = thickness * (0.48 + 0.52 * ndv) * 6.2832;
		vec3 rainbow = vec3(
			0.54 + 0.46 * cos(opd + 0.0),
			0.54 + 0.46 * cos(opd + 2.094),
			0.54 + 0.46 * cos(opd + 4.189)
		);
		// Boost vibrant soap-film saturation slightly so thin-film cyan/magenta/gold bands read cleanly!
		float rb_lum = dot(rainbow, vec3(0.299, 0.587, 0.114));
		rainbow = saturate(mix(vec3_splat(rb_lum), rainbow, 1.32));

		// High-definition curved environment reflection: live sky dome + crisp reflected clouds + horizon + hills!
		vec3 refl = reflect(-view_b, nb);
		vec3 sky_r = mix(sky_horizon, sky_top, pow(saturate(refl.y), 0.58));
		if (refl.y > 0.02)
		{
			vec2 cl_uv = refl.xz / (refl.y + 0.28) * 0.85 + vec2(sky_time * 0.035, -sky_time * 0.02);
			float cl = smoothstep(0.46, 0.74, vista_fbm(cl_uv));
			vec3 cl_col = mix(vec3(0.98, 0.99, 1.00), vec3(0.76, 0.80, 0.86), storm);
			cl_col = mix(cl_col, vec3(1.00, 0.82, 0.64), warm * 0.60);
			cl_col *= mix(1.0, 0.32, night);
			sky_r = mix(sky_r, cl_col, cl * smoothstep(0.02, 0.24, refl.y) * 0.72);
		}
		// Reflected curved meadow & distant hills silhouette below the horizon
		float hill_line = 0.03 * sin(atan2(refl.z, refl.x) * 4.0 + 1.1) + 0.02 * cos(atan2(refl.z, refl.x) * 7.0);
		vec3 gnd_r = mix(vec3(0.18, 0.40, 0.22), vec3(0.32, 0.50, 0.34), smoothstep(-0.65, -0.05, refl.y));
		gnd_r = mix(gnd_r, sky_under * 0.68, storm * 0.55 + night * 0.50);
		vec3 env_r = mix(gnd_r, sky_r, smoothstep(hill_line - 0.055, hill_line + 0.055, refl.y));
		// Crisp bright horizon gleam ribbon
		float hor_gleam = exp(-abs(refl.y - hill_line) * 18.0) * (1.0 - 0.55 * night);
		env_r += mix(sky_horizon, vec3(1.0, 0.98, 0.94), 0.45) * hor_gleam * 0.30;

		vec3 water_tint = mix(vec3(0.62, 0.92, 1.00), vec3(0.80, 0.94, 1.00), storm * 0.50);
		vec3 soap_film = mix(water_tint, rainbow, 0.46 + 0.48 * fresnel);
		vec3 body_col = mix(soap_film * 0.86, env_r * 1.12 + soap_film * 0.40, 0.42 + 0.42 * fresnel);
		body_col = mix(body_col, body_col * vec3(1.10, 0.96, 0.86), warm * 0.35);

		vec3 key_b = normalize(SUN + vec3(0.0, 1e-4, 0.0));

		if (!is_front)
		{
			// Inner far wall: delicate glass-like depth + realistic inverted internal caustic catchlight!
			vec3 h_in = normalize(view_b - key_b * 0.65 + vec3(0.0, -0.55, 0.0));
			float in_glint = pow(saturate(dot(nb, h_in)), 48.0) * 0.48 * (1.0 - 0.45 * storm);
			float a_back = saturate(0.04 + 0.20 * fresnel + 0.10 * rim_sharp);
			vec3 col_back = saturate(body_col * 0.92) * a_back + mix(vec3(0.86, 0.97, 1.0), rainbow, 0.45) * in_glint;
			gl_FragColor = vec4(col_back, a_back);
			return;
		}

		// Outer front wall: crystal-clear center + razor-crisp iridescent rim + multi-layered optical highlights!
		vec3 h1 = normalize(view_b + key_b);
		// Tight blazing sun reflection disc + crisp glossy halo
		float spec_sun = (pow(saturate(dot(nb, h1)), 220.0) * 1.65 + pow(saturate(dot(nb, h1)), 42.0) * 0.36)
			* (1.0 - 0.42 * storm) * (1.0 - 0.48 * night);
		// Sharp curved skylight window reflection (upper-left bright curved reflection, razor-sharp even in rain!)
		vec3 sky_w1 = normalize(vec3(-0.34, 0.86, 0.34));
		vec3 h2 = normalize(view_b + sky_w1);
		float ndh2 = saturate(dot(nb, h2));
		float spec_win = smoothstep(0.952, 0.986, ndh2) * 0.82 + pow(ndh2, 34.0) * 0.26;
		// Delicate secondary lower-right rim reflection bounce (completes the photographic sphere illusion!)
		vec3 sky_w2 = normalize(vec3(0.46, -0.52, 0.62));
		vec3 h3 = normalize(view_b + sky_w2);
		float spec_bounce = smoothstep(0.935, 0.982, dot(nb, h3)) * 0.28;

		vec3 spec_col = mix(vec3(1.00, 0.99, 0.98), vec3(1.00, 0.88, 0.72), warm * 0.50) * (spec_sun + spec_win)
			+ mix(vec3(0.74, 0.96, 1.00), rainbow, 0.50) * spec_bounce;

		// Razor-sharp optical edge highlight so silhouette definition pops crisply against any background
		float a_front = saturate(0.05 + 0.52 * fresnel + 0.24 * rim_sharp + 0.14 * rim_razor);
		vec3 edge_glow = mix(rainbow, vec3(0.94, 0.99, 1.00), 0.38) * (rim_sharp * 0.28 + rim_razor * 0.45);
		vec3 premul = saturate(body_col) * a_front + spec_col + edge_glow;
		gl_FragColor = vec4(premul, a_front);
		return;
	}

	// === INTERACTIVE 3D UNDERWATER FISH (kind == 19): iridescent scales, delicate fins & water-depth tint! ===
	if (kind == 19)
	{
		vec3 ray_f = normalize(world - CAMERA);
		vec3 view_f = -ray_f;
		vec3 key_f = normalize(SUN + vec3(0.0, 1e-4, 0.0));
		float ndl_f = saturate(dot(n, key_f));
		float hemi_f = 0.5 + 0.5 * n.y;
		float rim_f = pow(1.0 - saturate(abs(dot(n, view_f))), 2.4);
		vec3 col_f = primary;
		float gloss_f = 0.0;
		if (part == 0)
		{
			// Iridescent koi/reef patterning + shimmering fish scales & pearlescent belly
			float stripe = smoothstep(0.10, 0.55, sin(lp.z * 7.5 + lp.y * 3.0));
			col_f = mix(primary, accent, stripe * 0.42);
			col_f = mix(col_f, vec3(0.95, 0.96, 0.98), smoothstep(-0.04, -0.26, lp.y) * 0.58);
			float scales = 0.92 + 0.08 * sin(lp.z * 38.0) * cos(lp.y * 34.0);
			col_f *= scales;
			vec3 h_f = normalize(view_f + key_f);
			gloss_f = pow(saturate(dot(n, h_f)), 24.0) * 0.48;
		}
		else if (part == 1 || part == 2)
		{
			// Delicate sunlit dorsal/pectoral/forked tail fins
			col_f = mix(primary, accent, 0.65) * 1.08;
			gloss_f = 0.14 * rim_f;
		}
		else
		{
			// Glossy 3D eyes
			col_f = vec3(0.06, 0.07, 0.09);
			vec3 h_e = normalize(view_f + key_f);
			gloss_f = smoothstep(0.84, 0.94, dot(n, h_e)) * 0.95;
		}
		vec3 amb_f = mix(vec3(0.28, 0.48, 0.58), vec3(0.62, 0.80, 0.88), hemi_f);
		float dir_f = 0.68 * (0.35 + 0.65 * ndl_f) * (1.0 - 0.55 * storm);
		vec3 lit_f = col_f * (amb_f + vec3_splat(dir_f)) + vec3_splat(gloss_f) + col_f * rim_f * 0.22;
		// Subtle turquoise water absorption when looking down at fish from above water (extra = submergeDepth)
		lit_f = mix(lit_f, vec3(0.08, 0.36, 0.52), saturate(extra * 0.52));
		gl_FragColor = vec4(saturate(lit_f), 0.0);
		return;
	}

	// === WILDLIFE WING-WASH DUST / SNOW PUFFS (kind == 17) & FLUTTERING FEATHERS (kind == 18) ===
	if (kind == 17 || kind == 18)
	{
		vec3 ray_d = normalize(world - CAMERA);
		vec3 view_d = -ray_d;
		vec3 key_d = normalize(SUN + vec3(0.0, 1e-4, 0.0));
		float ndl_d = saturate(dot(n, key_d));
		float hemi_d = 0.5 + 0.5 * n.y;
		if (kind == 17)
		{
			// Silky sunlit volumetric puff (feathered soft Fresnel edge + wispy cloud noise, pre-DAY_LIGHT!)
			float edge_soft = pow(saturate(abs(dot(n, view_d))), 1.45);
			float wisp = 0.72 + 0.28 * vista_fbm(world.xz * 0.032 + vec2(world.y * 0.024, -sky_time * 0.50));
			float a_puff = saturate(extra * edge_soft * wisp * 0.72);
			if (a_puff < 0.01)
			{
				discard;
			}
			vec3 amb_p = mix(vec3(0.58, 0.58, 0.62), vec3(0.84, 0.86, 0.90), hemi_d);
			float dir_p = 0.36 * (0.45 + 0.55 * ndl_d) * (1.0 - 0.55 * storm);
			vec3 lit_p = primary * (amb_p + vec3_splat(dir_p));
			gl_FragColor = vec4(saturate(lit_p), a_puff);
			return;
		}
		else
		{
			// Tiny vibrant fluttering bird feather caught in takeoff slipstream
			float a_f = saturate(extra);
			if (a_f < 0.02)
			{
				discard;
			}
			vec3 amb_f = mix(vec3(0.46, 0.46, 0.52), vec3(0.72, 0.76, 0.82), hemi_d);
			float dir_f = 0.65 * (0.35 + 0.65 * ndl_d) * (1.0 - 0.55 * storm);
			vec3 lit_f = primary * (amb_f + vec3_splat(dir_f));
			gl_FragColor = vec4(saturate(lit_f), a_f);
			return;
		}
	}

	// === LIVING 3D WILDLIFE: DAYTIME BIRDS (kind == 12) & NOCTURNAL BATS (kind == 13) ===
	// Rendered into the main SM64 3D scene buffer (pre-DAY_LIGHT, alpha=0.0 caster mark),
	// so fs_final.sc automatically applies exact DAY_LIGHT, level haze, MSAA & Photo Mode DoF!
	if (kind == 12 || kind == 13)
	{
		vec3 ray_w = normalize(world - CAMERA);
		vec3 view_w = -ray_w;
		vec3 key_w = normalize(SUN + vec3(0.0, 1e-4, 0.0));
		float ndl_w = saturate(dot(n, key_w));
		float wrap_w = mix(0.32 + 0.68 * ndl_w, 0.62 + 0.38 * ndl_w, storm);
		float hemi_w = 0.5 + 0.5 * n.y;
		float rim_w = pow(1.0 - saturate(abs(dot(n, view_w))), 2.6);

		if (kind == 12 && variant == 5)
		{
			// === SLEEK OVERHEAD MIGRATORY V-FLOCK BIRD (swept gull wings, crisp two-tone plumage!) ===
			vec3 col_f = primary;
			if (part == 0)
			{
				col_f = mix(primary, mix(primary, vec3(0.98, 0.96, 0.92), 0.25), smoothstep(0.15, -0.55, n.y));
			}
			else if (part == 1)
			{
				col_f = vec3(0.95, 0.74, 0.24);
			}
			else if (part == 2)
			{
				col_f = mix(primary, accent, 0.65);
			}
			else
			{
				float span_f = saturate(abs(lp.x) / 2.16);
				col_f = mix(primary, accent, smoothstep(0.42, 0.88, span_f));
			}
			vec3 amb_f = mix(vec3(0.46, 0.48, 0.54), vec3(0.72, 0.76, 0.84), hemi_w) * mix(0.68, 0.82, storm);
			float dir_f = 0.72 * wrap_w * (0.50 + 0.50 * SHADE) * (1.0 - 0.62 * storm);
			vec3 lit_f = col_f * (amb_f + vec3_splat(dir_f));
			lit_f += col_f * rim_w * mix(0.16, 0.28, warm) * (1.0 - 0.75 * storm);
			gl_FragColor = vec4(saturate(lit_f), 0.0);
			return;
		}
		else if (kind == 12)
		{
			// === SUPER MARIO ODYSSEY STYLE PLUMP MACAW / SONGBIRD SHADING ===
			// Matches the vibrant plump scarlet/blue/yellow Odyssey birds: white/yellow face mask,
			// cute cheek-feather marks, glossy big 3D eyes with catchlight, curved ivory beak & rainbow wings!
			vec3 col_b = primary;
			float eye_gloss = 0.0;
			if (part == 0)
			{
				// Soft sunlit plush belly gradient (slightly warmer/softer underneath)
				col_b = mix(primary, mix(primary, vec3(0.98, 0.92, 0.80), 0.28), smoothstep(0.15, -0.55, n.y));
				// Iconic Odyssey white eye-mask + sunny-yellow lower cheek + cute subtle macaw cheek feather dashes!
				vec2 eye_d = vec2((lp.z - 0.46) / 0.20, (lp.y - 0.61) / 0.17);
				float side_face = smoothstep(0.11, 0.21, abs(lp.x));
				float mask_r = length(eye_d);
				float yellow_ring = (1.0 - smoothstep(0.86, 1.14, mask_r)) * side_face * smoothstep(0.67, 0.50, lp.y);
				float white_mask = (1.0 - smoothstep(0.66, 0.86, mask_r)) * side_face;
				vec3 cheek_col = (variant == 2) ? vec3(0.98, 0.56, 0.20) : (variant == 3 || variant == 4) ? vec3(0.96, 0.88, 0.78) : vec3(0.99, 0.86, 0.18);
				col_b = mix(col_b, cheek_col, yellow_ring * 0.94);
				col_b = mix(col_b, vec3(0.99, 0.98, 0.95), white_mask);
				// Subtle cute macaw cheek-feather strokes right beneath the white eye mask!
				float in_cheek = side_face * smoothstep(0.56, 0.50, lp.y) * smoothstep(0.42, 0.47, lp.y) * (1.0 - smoothstep(0.75, 1.06, mask_r));
				float dashes = smoothstep(0.55, 0.82, sin(lp.y * 125.0) * sin(lp.z * 85.0));
				col_b = mix(col_b, vec3(0.24, 0.20, 0.18), in_cheek * dashes * 0.55);
			}
			else if (part == 1)
			{
				// Iconic curved Odyssey macaw beak: clean warm parchment-ivory (or golden ivory on doves/gulls)
				vec3 beak_base = (variant == 3 || variant == 4) ? vec3(0.98, 0.74, 0.20) : vec3(0.86, 0.81, 0.78);
				vec3 beak_tip  = (variant == 3 || variant == 4) ? vec3(0.88, 0.52, 0.10) : vec3(0.60, 0.55, 0.54);
				float tip_t = smoothstep(0.64, 0.85, lp.z);
				col_b = mix(beak_base, beak_tip, tip_t);
			}
			else if (part == 2)
			{
				// Long graceful tapered tail with bright sky-blue Odyssey feather tip!
				float tip = smoothstep(-0.98, -1.32, lp.z);
				vec3 tail_tip = (variant == 0) ? vec3(0.14, 0.62, 0.98) : accent;
				col_b = mix(primary, tail_tip, tip * 0.95);
			}
			else if (part == 4)
			{
				// Cute stubby golden-orange feet
				col_b = vec3(0.94, 0.56, 0.14);
			}
			else if (part == 5)
			{
				// Big expressive glossy Odyssey black eyes with crisp white Nintendo catchlight!
				col_b = vec3(0.05, 0.05, 0.07);
				vec3 h_eye = normalize(view_w + key_w);
				float spec_dot = smoothstep(0.86, 0.94, dot(n, h_eye));
				eye_gloss = spec_dot * 1.15 + pow(saturate(dot(n, h_eye)), 18.0) * 0.35;
			}
			else
			{
				// === LAYERED RAINBOW ODYSSEY WING FEATHERS! ===
				// Compute exact normalized span along the wing (works cleanly whether open OR foreshortened folded!)
				float w_dist = length(lp - vec3(sign(lp.x) * 0.34, 0.42, 0.04));
				float wing_len = mix(1.28, 0.62, saturate(extra));
				float span_t = saturate(w_dist / wing_len);
				if (variant == 0)
				{
					// Exact Photo Match: Scarlet Red -> Sunny Yellow -> Fresh Green -> Sky Blue primary tips!
					vec3 c0 = vec3(0.96, 0.24, 0.16);
					vec3 c1 = vec3(0.99, 0.86, 0.14);
					vec3 c2 = vec3(0.24, 0.84, 0.34);
					vec3 c3 = vec3(0.14, 0.60, 0.98);
					col_b = mix(c0, c1, smoothstep(0.18, 0.38, span_t));
					col_b = mix(col_b, c2, smoothstep(0.42, 0.64, span_t));
					col_b = mix(col_b, c3, smoothstep(0.68, 0.88, span_t));
				}
				else if (variant == 1)
				{
					// Odyssey Blue & Gold Macaw: Cerulean -> Turquoise -> Sunny Gold -> Royal Blue tips!
					vec3 c0 = vec3(0.14, 0.58, 0.96);
					vec3 c1 = vec3(0.16, 0.82, 0.72);
					vec3 c2 = vec3(0.98, 0.84, 0.18);
					vec3 c3 = vec3(0.10, 0.28, 0.72);
					col_b = mix(c0, c1, smoothstep(0.20, 0.42, span_t));
					col_b = mix(col_b, c2, smoothstep(0.48, 0.70, span_t));
					col_b = mix(col_b, c3, smoothstep(0.74, 0.92, span_t));
				}
				else if (variant == 2)
				{
					// Odyssey Sunny Canary / Tropical: Gold -> Lime Green -> Coral Red tips!
					vec3 c0 = vec3(0.99, 0.82, 0.14);
					vec3 c1 = vec3(0.40, 0.86, 0.26);
					vec3 c2 = vec3(0.96, 0.28, 0.18);
					col_b = mix(c0, c1, smoothstep(0.24, 0.54, span_t));
					col_b = mix(col_b, c2, smoothstep(0.60, 0.86, span_t));
				}
				else
				{
					// Royal Castle White Dove / Coastal Seagull
					col_b = mix(primary, accent, smoothstep(0.56, 0.90, span_t) * 0.92);
				}
			}

			// Clean, lush, 100% solid Nintendo Mario Odyssey velvet-plush lighting (alpha=0.0 caster mark = ZERO SSAO speckles!)
			vec3 amb_b = mix(vec3(0.44, 0.44, 0.50), vec3(0.68, 0.72, 0.80), hemi_w) * mix(0.66, 0.82, storm);
			float dir_b = 0.70 * wrap_w * (0.48 + 0.52 * SHADE) * (1.0 - 0.62 * storm);
			vec3 lit_b = col_b * (amb_b + vec3_splat(dir_b)) + vec3_splat(eye_gloss);
			// Soft plush sunlit velvet sheen on vibrant feathers (especially warm at sunset!)
			lit_b += col_b * rim_w * mix(0.14, 0.24, warm) * (1.0 - 0.75 * storm);
			gl_FragColor = vec4(saturate(lit_b), 0.0);
			return;
		}
		else
		{
			// 3D Nocturnal Bat: solid dark midnight fur, pointed ears & moonlit scalloped leathery wings!
			vec3 col_bat = primary;
			if (part == 1)
			{
				col_bat = mix(primary, accent * 1.10, 0.40);
			}
			else if (part == 2)
			{
				float rib = 0.84 + 0.16 * abs(sin(abs(lp.x) * 8.5));
				col_bat = accent * rib;
			}

			vec3 amb_bat = mix(vec3(0.28, 0.30, 0.42), vec3(0.48, 0.52, 0.68), hemi_w);
			float dir_bat = 0.62 * wrap_w * (1.0 - 0.55 * storm);
			vec3 lit_bat = col_bat * (amb_bat + vec3_splat(dir_bat));
			float moon_back = 0.45 + 0.55 * saturate(dot(ray_w, key_w) * 0.5 + 0.5);
			lit_bat += vec3(0.32, 0.42, 0.68) * rim_w * moon_back * (part == 2 ? 0.38 : 0.22);
			gl_FragColor = vec4(saturate(lit_bat), 0.0);
			return;
		}
	}

	vec3 v_cam       = seen(world - CAMERA);
	float sky_lp     = sea_or_ctr + v_cam.y / (max(v_cam.z, 1.0) * TAN_HALF_FOV);
	if (has_3d_sea < 0.5 && sky_lp < clip_lp)
	{
		discard;
	}
	float above_sea  = world.y - sea_or_ctr;

	vec3 ray = normalize(world - CAMERA);
	vec3 view_dir = -ray;
	// SUN in u_scene is already scene->day.light_from (tracks Sun by day/sunset & Moon at night!)
	vec3 key_dir = normalize(SUN + vec3(0.0, 1e-4, 0.0));
	float ndl = saturate(dot(n, key_dir));
	float wrap_lit = mix(0.28 + 0.72 * ndl, 0.60 + 0.40 * ndl, storm);
	float hemi = 0.5 + 0.5 * n.y;
	float rim = pow(1.0 - saturate(dot(n, view_dir)), 3.2) * saturate(dot(ray, key_dir) * 0.5 + 0.5);
	// Warm dusk/dawn factor (glows cozy windows during golden sunset, twilight, rain & night!)
	float dusk = saturate(1.0 - sun_disc.y * 2.5) * (1.0 - night);

	// World-space organic multi-scale noise (adds crisp distant meadow, tree-tuft & rock-face texture!)
	float fbm_macro  = vista_fbm(world.xz * 0.00018);
	float fbm_fine   = vista_fbm(world.xz * 0.00078 + vec2(world.y * 0.00035, -world.y * 0.00025));
	float fbm_detail = vista_fbm(world.xz * 0.0028 + vec2(-world.y * 0.0008, world.y * 0.0006));

	vec3 albedo = primary;
	float emissive = 0.0;
	vec3 emissive_col = vec3(1.0, 0.80, 0.40);
	float spec = 0.0;
	float mist_override = 0.0;
	float out_alpha = 1.0;

	if (kind == 0)
	{
		// === FAR SCULPTED ALPINE & OCEAN-ISLAND MOUNTAINS (zero horizontal stripes!) ===
		float elev = saturate(lp.y);
		float slope_flat = smoothstep(0.32, 0.78, n.y);
		// Organic 3D-warped alpine granite & mossy cliffs (replaces periodic sin() zebra bands!)
		float rock_grain = vista_fbm(world.xz * 0.0011 + vec2(world.y * 0.0014, -world.y * 0.0009));
		float rock_var = mix(0.76, 1.16, rock_grain * 0.65 + fbm_detail * 0.35);
		vec3 cliff_col = accent * rock_var;
		vec3 forest_col = primary * mix(0.74, 1.18, fbm_detail * 0.55 + fbm_fine * 0.45);
		// Organic forested valleys climbing high up gentler slopes; rock exposed naturally on steeper crags
		float is_ocean_island = (biome_id > 5.5) ? 1.0 : 0.0;
		float tree_top = mix(0.62, 0.86, is_ocean_island);
		float organic_warp = (fbm_macro - 0.5) * 0.34 + (fbm_fine - 0.5) * 0.16;
		float tree_line = (1.0 - smoothstep(0.24, tree_top, elev + organic_warp)) * smoothstep(0.22, 0.60, n.y + (fbm_fine - 0.5) * 0.18);
		albedo = mix(cliff_col, forest_col, saturate(tree_line));

		// True 3D world-space sandy/rocky coast, glistening wet tidal zone & rhythmic crashing waves!
		if (has_3d_sea > 0.5 && above_sea < 680.0)
		{
			float wave_energy = 1.0 + 0.75 * storm + 0.35 * wetness;
			// Organic shoreline variation so waves never break in a uniform straight line
			float phase_j = fbm_macro * 5.5 + fbm_fine * 2.4;
			// Rhythmic wave surge rising & receding along the coast + 2 incoming surf lines rolling inward!
			float surge = 0.5 + 0.5 * sin(sky_time * 1.75 + world.x * 0.00038 - world.z * 0.00032 + phase_j);
			float runup_h = (130.0 + 175.0 * surge) * wave_energy;
			// Incoming parallel foam bands marching up the lower mountain slope
			float bands = 0.5 + 0.5 * sin(above_sea * 0.036 - sky_time * 2.85 + phase_j * 1.6);
			float lacy_foam = smoothstep(0.36, 0.84, bands * (0.55 + 0.45 * fbm_detail));

			// Warm coastal rock/sand strip just above high-tide mark
			float coast_sand = 1.0 - smoothstep(40.0, 480.0, above_sea);
			vec3 sand_col = mix(vec3(0.74, 0.68, 0.52), vec3(0.52, 0.50, 0.46), fbm_detail);
			albedo = mix(albedo, sand_col, coast_sand * 0.50);

			// Wet glistening dark rock band constantly splashed by waves
			float wet_zone = 1.0 - smoothstep(40.0, runup_h * 1.35 + 110.0, above_sea);
			albedo *= (1.0 - 0.30 * wet_zone);
			spec = max(spec, wet_zone * 0.24);

			// Bright white breaking surf foam surging up & pulling back along the shoreline
			float break_mask = (1.0 - smoothstep(0.0, runup_h, max(above_sea, 0.0)));
			float foam_core = saturate(break_mask * (0.48 + 0.52 * lacy_foam) + (1.0 - smoothstep(0.0, 72.0 * wave_energy, max(above_sea, 0.0))) * 0.65);

			// Tall dramatic white splash/spray bursts where swells slam into steeper rocky cliffs!
			float cliff_steep = 1.0 - smoothstep(0.38, 0.78, n.y);
			float crash_pulse = pow(0.5 + 0.5 * sin(sky_time * 2.15 + world.x * 0.00075 + world.z * 0.00068 + phase_j * 2.0), 3.0);
			float splash_h = (220.0 + 260.0 * crash_pulse) * wave_energy * cliff_steep;
			float splash_mist = (1.0 - smoothstep(20.0, max(splash_h, 40.0), max(above_sea, 0.0))) * cliff_steep * crash_pulse * smoothstep(0.26, 0.78, fbm_detail);

			vec3 surf_col = mix(vec3(0.76, 0.90, 0.96), vec3(0.96, 0.98, 1.0), saturate(foam_core * 0.7 + splash_mist));
			albedo = mix(albedo, surf_col, saturate(foam_core * 0.85 + splash_mist * 0.75));
			emissive = max(emissive, (foam_core * 0.05 + splash_mist * 0.08) * (1.0 - 0.65 * night));
			emissive_col = mix(vec3(0.84, 0.93, 1.0), vec3(1.0, 0.86, 0.70), warm);
		}

		// Organic wind-blown snow on upper crests & ledges
		float snow_strength = max(extra, snows * 1.45);
		if (snow_strength > 0.05)
		{
			float snow_line = (snow_strength > 1.5) ? 0.30 : mix(0.74, 0.54, saturate(snow_strength));
			float drift = (fbm_macro - 0.5) * 0.24 + (fbm_fine - 0.5) * 0.12;
			float height_snow = smoothstep(snow_line + drift - 0.08, snow_line + drift + 0.12, elev);
			float ledge_snow = smoothstep(0.42, 0.76, n.y + (fbm_detail - 0.5) * 0.22);
			float snow_mask = saturate(height_snow * mix(ledge_snow, 1.0, smoothstep(0.88, 0.99, elev)));
			vec3 snow_col = mix(vec3(0.74, 0.82, 0.92), vec3(0.95, 0.97, 1.0), slope_flat * 0.6 + fbm_detail * 0.4);
			albedo = mix(albedo, snow_col, snow_mask);
			spec = snow_mask * 0.14;
		}
	}
	else if (kind == 7)
	{
		// === ROLLING EMERALD FOOTHILLS (textured Castle-matched grass + dappled distant woodland groves) ===
		float elev = saturate(lp.y);
		float grove = smoothstep(0.40, 0.68, fbm_macro * 0.60 + fbm_fine * 0.40);
		float grass_grain = 0.86 + 0.28 * fbm_detail;
		vec3 meadow = mix(primary * 0.86, primary * 1.14, elev * 0.45 + fbm_fine * 0.55) * grass_grain;
		vec3 woods  = primary * vec3(0.58, 0.76, 0.62) * (0.76 + 0.48 * fbm_detail);
		albedo = mix(meadow, woods, grove * 0.58);
		// Subtle warm earth/stone peeking on steeper hillsides
		float steep = 1.0 - smoothstep(0.52, 0.82, n.y);
		albedo = mix(albedo, accent * (0.82 + 0.30 * fbm_detail), steep * 0.32);
		// True 3D world-space sandy beach, wet tidal zone & rhythmic crashing waves on coastal hills!
		if (has_3d_sea > 0.5 && above_sea < 640.0)
		{
			float wave_energy = 1.0 + 0.75 * storm + 0.35 * wetness;
			float phase_j = fbm_macro * 5.5 + fbm_fine * 2.4;
			float surge = 0.5 + 0.5 * sin(sky_time * 1.75 + world.x * 0.00040 - world.z * 0.00034 + phase_j);
			float runup_h = (120.0 + 165.0 * surge) * wave_energy;
			float bands = 0.5 + 0.5 * sin(above_sea * 0.038 - sky_time * 2.85 + phase_j * 1.6);
			float lacy_foam = smoothstep(0.36, 0.84, bands * (0.55 + 0.45 * fbm_detail));

			float coast_sand = 1.0 - smoothstep(40.0, 440.0, above_sea);
			vec3 sand_col = mix(vec3(0.74, 0.68, 0.50), vec3(0.54, 0.52, 0.46), fbm_detail);
			albedo = mix(albedo, sand_col, coast_sand * 0.54);

			float wet_zone = 1.0 - smoothstep(30.0, runup_h * 1.35 + 100.0, above_sea);
			albedo *= (1.0 - 0.28 * wet_zone);
			spec = max(spec, wet_zone * 0.22);

			float break_mask = (1.0 - smoothstep(0.0, runup_h, max(above_sea, 0.0)));
			float foam_core = saturate(break_mask * (0.48 + 0.52 * lacy_foam) + (1.0 - smoothstep(0.0, 68.0 * wave_energy, max(above_sea, 0.0))) * 0.62);

			float cliff_steep = 1.0 - smoothstep(0.45, 0.82, n.y);
			float crash_pulse = pow(0.5 + 0.5 * sin(sky_time * 2.10 + world.x * 0.00072 + world.z * 0.00064 + phase_j * 2.0), 3.0);
			float splash_h = (190.0 + 230.0 * crash_pulse) * wave_energy * cliff_steep;
			float splash_mist = (1.0 - smoothstep(20.0, max(splash_h, 40.0), max(above_sea, 0.0))) * cliff_steep * crash_pulse * smoothstep(0.28, 0.78, fbm_detail);

			vec3 surf_col = mix(vec3(0.76, 0.90, 0.96), vec3(0.96, 0.98, 1.0), saturate(foam_core * 0.7 + splash_mist));
			albedo = mix(albedo, surf_col, saturate(foam_core * 0.84 + splash_mist * 0.70));
			emissive = max(emissive, (foam_core * 0.05 + splash_mist * 0.07) * (1.0 - 0.65 * night));
			emissive_col = mix(vec3(0.84, 0.93, 1.0), vec3(1.0, 0.86, 0.70), warm);
		}
		// Frost & snow blanket in winter biomes or snowy weather
		float winter = max(saturate(extra - 0.5), snows * 0.85);
		if (winter > 0.05)
		{
			float sn = smoothstep(0.32, 0.72, n.y + (fbm_fine - 0.5) * 0.25) * winter;
			albedo = mix(albedo, vec3(0.90, 0.94, 0.98), sn);
			spec = sn * 0.10;
		}
	}
	else if (kind == 1)
	{
		// === GROUNDED TOAD TOWN MUSHROOM HOUSE ===
		if (part == 0)
		{
			// Submerged base (lp.y < 0.02) blends into hill grass -> subtle mossy stone lip -> warm cream stucco wall
			float stone_pat = 0.88 + 0.12 * sin(lp.y * 42.0) * cos(atan2(lp.z, lp.x) * 10.0);
			vec3 turf_blend = vec3(0.20, 0.48, 0.14) * (0.88 + 0.20 * fbm_detail);
			vec3 plinth = vec3(0.54, 0.53, 0.48) * stone_pat;
			vec3 plaster = vec3(0.93, 0.89, 0.80) * (0.94 + 0.06 * fbm_fine);
			vec3 base_col = mix(turf_blend, plinth, smoothstep(-0.08, 0.04, lp.y));
			albedo = mix(base_col, plaster, smoothstep(0.08, 0.15, lp.y));
		}
		else if (part == 1)
		{
			// Cream underside gills under the mushroom cap vs warm dark wood door & window frames
			albedo = (lp.y > 0.48) ? vec3(0.90, 0.84, 0.72) : vec3(0.42, 0.27, 0.15);
		}
		else if (part == 2)
		{
			// Refined velvety mushroom cap roof with crisp soft-edged 3D polka dots
			vec3 cap_dir = normalize(vec3(lp.x, max(lp.y - 0.56, -0.10), lp.z));
			float dot_mask = 0.0;
			dot_mask = max(dot_mask, 1.0 - smoothstep(0.28, 0.34, length(cap_dir - vec3(0.0, 1.0, 0.0))));
			for (int k = 0; k < 5; k++)
			{
				float a = float(k) * 1.256637 + 0.3;
				vec3 spot = normalize(vec3(cos(a) * 0.84, 0.44, sin(a) * 0.84));
				dot_mask = max(dot_mask, 1.0 - smoothstep(0.26, 0.32, length(cap_dir - spot)));
			}
			vec3 spot_col = accent * (0.95 + 0.05 * fbm_fine);
			albedo = mix(primary * (0.92 + 0.08 * fbm_fine), spot_col, dot_mask);
			// Gentle snow dusting on top of roof in snowy weather or snow stages
			if (winter_env > 0.1)
			{
				albedo = mix(albedo, vec3(0.93, 0.96, 1.0), smoothstep(0.55, 0.86, n.y) * winter_env * 0.72);
			}
			spec = 0.08;
		}
		else if (part == 3)
		{
			// Brick chimney & tiny garden tree trunks
			albedo = (lp.y > 0.65) ? vec3(0.62, 0.36, 0.28) : vec3(0.38, 0.25, 0.15);
		}
		else if (part == 4)
		{
			// Cozy weather-responsive windows: cool reflective glass in bright sun,
			// warm inviting amber candlelight during rain/storm, sunset/dusk & starry night!
			float glow = saturate(0.04 + 1.15 * night + 0.76 * dusk + 0.72 * storm + 0.25 * wetness);
			albedo = mix(vec3(0.30, 0.44, 0.58), vec3(1.0, 0.84, 0.46), glow);
			emissive = glow * mix(1.05, 1.45, night);
			emissive_col = vec3(1.0, 0.76, 0.34);
		}
		else if (part == 5)
		{
			// Soft wispy chimney smoke (slightly thicker & warmer-lit on rainy/winter nights)
			vec3 smoke_day = mix(vec3(0.86, 0.88, 0.92), vec3(0.48, 0.52, 0.58), storm);
			albedo = mix(smoke_day, vec3(0.22, 0.26, 0.38), night);
			mist_override = saturate(0.42 + (lp.y - 1.45) * 0.95 - 0.10 * storm);
		}
		else
		{
			// Lush tiny garden trees flanking each Toad cottage (snow-dusted in winter!)
			albedo = vec3(0.20, 0.46, 0.18) * mix(0.76, 1.16, hemi);
			if (winter_env > 0.1)
			{
				albedo = mix(albedo, vec3(0.88, 0.93, 0.98), smoothstep(0.38, 0.78, n.y) * winter_env * 0.70);
			}
		}
	}
	else if (kind == 2)
	{
		// === GRACEFUL PEACH'S CASTLE OUTPOST WATCHTOWER ===
		if (part == 0)
		{
			float ang = atan2(lp.z, lp.x);
			float courses = 0.92 + 0.08 * sin(lp.y * 30.0) * cos(ang * 8.0);
			vec3 stone = mix(vec3(0.72, 0.72, 0.74), vec3(0.88, 0.88, 0.90), smoothstep(-0.15, 0.35, lp.y));
			albedo = stone * courses * (0.94 + 0.06 * fbm_fine);
		}
		else if (part == 1)
		{
			float shingles = 0.90 + 0.10 * sin(lp.y * 38.0);
			albedo = primary * shingles;
			if (snows > 0.1)
			{
				albedo = mix(albedo, vec3(0.92, 0.96, 1.0), smoothstep(0.45, 0.80, n.y) * snows * 0.65);
			}
			spec = 0.08;
		}
		else if (part == 2)
		{
			albedo = accent;
			spec = 0.30;
		}
		else
		{
			float glow = saturate(0.05 + 1.18 * night + 0.74 * dusk + 0.68 * storm + 0.25 * wetness);
			albedo = mix(vec3(0.28, 0.42, 0.56), vec3(1.0, 0.82, 0.42), glow);
			emissive = glow * mix(1.05, 1.42, night);
			emissive_col = vec3(1.0, 0.75, 0.32);
		}
	}
	else if (kind == 3)
	{
		// === SKY-ONLY CRAGGY FLOATING ISLAND ===
		if (part == 0)
		{
			float strata = 0.82 + 0.18 * sin(lp.y * 22.0 + fbm_macro * 4.5);
			float ao = mix(0.62, 1.04, saturate(lp.y + 1.15));
			albedo = accent * strata * ao * (0.86 + 0.24 * fbm_fine);
		}
		else if (part == 1)
		{
			albedo = primary * mix(0.82, 1.14, hemi * 0.7 + fbm_fine * 0.3);
		}
		else if (part == 2)
		{
			albedo = primary * vec3(0.88, 0.98, 0.84) * mix(0.72, 1.16, hemi);
		}
		else
		{
			albedo = vec3(0.42, 0.27, 0.16);
		}
	}
	else if (kind == 8)
	{
		// === PASS 2: TRUE ALPHA-BLENDED PARABOLIC WATERFALL & BILLOWING SPRAY MIST PLUME ===
		float strength = extra;
		if (part == 0)
		{
			// Primary gravity-arc tumbling water curtain with multi-speed foam filaments
			float f = saturate((0.14 - lp.y) / 2.55);
			float hw = 0.15 + 0.15 * pow(f, 0.85);
			float u = abs(lp.x) / max(hw, 0.05);
			float flow1 = vista_fbm(vec2(lp.x * 9.0, lp.y * 2.6 + sky_time * 3.6));
			float flow2 = vista_fbm(vec2(lp.x * 18.0 + 4.3, lp.y * 5.4 + sky_time * 6.4));
			float streaks = saturate(flow1 * 0.60 + flow2 * 0.40);
			float lip_foam = smoothstep(0.18, 0.0, f);
			float foam = saturate(smoothstep(0.30, 0.78, streaks) * 0.82 + lip_foam * 0.65);
			// Soft organic edge tendrils & smooth bottom dissolution into airborne mist!
			float edge_fade = 1.0 - smoothstep(0.46, 0.98, u + (flow1 - 0.5) * 0.34);
			float top_fade  = smoothstep(0.0, 0.045, f);
			float bot_fade  = 1.0 - smoothstep(0.42, 0.98, f + (flow2 - 0.5) * 0.24);
			out_alpha = saturate(edge_fade * top_fade * bot_fade * (0.48 + 0.44 * foam) * strength);
			albedo = mix(primary, accent, foam);
			emissive = (0.08 + 0.08 * foam) * (1.0 - 0.70 * night) * (1.0 - 0.55 * storm);
			emissive_col = mix(vec3(0.84, 0.93, 1.0), vec3(1.0, 0.86, 0.68), warm);
		}
		else if (part == 1)
		{
			// Secondary translucent spray veil billowing around the cascade
			float f = saturate((-0.18 - lp.y) / 2.45);
			float hw = 0.22 + 0.34 * pow(f, 0.85);
			float u = abs(lp.x) / max(hw, 0.06);
			float wisp = vista_fbm(vec2(lp.x * 4.8 + sky_time * 0.22, lp.y * 2.1 + sky_time * 2.2));
			float edge_fade = 1.0 - smoothstep(0.25, 0.95, u + (wisp - 0.5) * 0.35);
			float vert_fade = smoothstep(0.0, 0.22, f) * (1.0 - smoothstep(0.50, 0.98, f));
			out_alpha = saturate(edge_fade * vert_fade * smoothstep(0.26, 0.76, wisp) * 0.38 * strength);
			albedo = mix(primary * 0.92, accent, 0.68);
			mist_override = 0.32;
		}
		else
		{
			// Lower billowing mist plume where falling water atomizes into the clouds
			float f = saturate((-1.15 - lp.y) / 1.55);
			float hw = 0.38 + 0.34 * pow(f, 0.85);
			float u = abs(lp.x) / max(hw, 0.08);
			float cloud = vista_fbm(vec2(lp.x * 3.4 - sky_time * 0.18, lp.y * 2.4 + sky_time * 1.15));
			float rad = length(vec2(u, (f - 0.45) * 1.65));
			float mask = (1.0 - smoothstep(0.25, 0.96, rad + (cloud - 0.5) * 0.32));
			out_alpha = saturate(mask * smoothstep(0.28, 0.78, cloud) * 0.34 * strength);
			albedo = accent;
			mist_override = 0.45;
		}
		if (out_alpha < 0.01)
		{
			discard;
		}
	}
	else if (kind == 9)
	{
		// === DISTANT LEVEL 2 LANDMARK: STEPPED STONE SKY FORTRESS ===
		if (part == 0)
		{
			// Stratified craggy floating cliff rock
			float strata = 0.82 + 0.18 * sin(lp.y * 22.0 + fbm_macro * 4.5);
			albedo = accent * strata * mix(0.64, 1.05, saturate(lp.y + 1.15)) * (0.86 + 0.22 * fbm_fine);
		}
		else if (part == 1)
		{
			// Mossy green fortress plateau turf
			albedo = vec3(0.22, 0.50, 0.18) * mix(0.84, 1.14, hemi * 0.7 + fbm_detail * 0.3);
		}
		else if (part == 2)
		{
			// Weathered dressed grey fortress stone blocks & battlements
			float blocks = 0.90 + 0.10 * sin(lp.y * 36.0) * cos((lp.x + lp.z) * 24.0);
			vec3 moss = vec3(0.32, 0.42, 0.28);
			albedo = mix(moss, primary * blocks * (0.92 + 0.10 * fbm_fine), smoothstep(0.18, 0.42, lp.y));
		}
		else if (part == 3)
		{
			albedo = vec3(0.46, 0.30, 0.18);
		}
		else if (part == 4)
		{
			// Warm glowing fortress watchtower slit windows at dusk/rain/night
			float glow = saturate(0.08 + 1.15 * night + 0.72 * dusk + 0.65 * storm);
			albedo = mix(vec3(0.28, 0.38, 0.48), vec3(1.0, 0.80, 0.38), glow);
			emissive = glow * mix(1.0, 1.40, night);
			emissive_col = vec3(1.0, 0.74, 0.32);
		}
		else
		{
			albedo = vec3(0.20, 0.48, 0.18) * mix(0.76, 1.14, hemi);
		}
	}
	else if (kind == 10)
	{
		// === DISTANT ROYAL CASTLE SILHOUETTE (seen across the valley from Level 1!) ===
		if (part == 0)
		{
			float courses = 0.92 + 0.08 * sin(lp.y * 32.0) * cos((lp.x + lp.z) * 18.0);
			vec3 turf_blend = vec3(0.20, 0.48, 0.14) * (0.88 + 0.18 * fbm_detail);
			vec3 stone = vec3(0.88, 0.88, 0.91) * courses * (0.94 + 0.06 * fbm_fine);
			albedo = mix(turf_blend, stone, smoothstep(-0.14, 0.04, lp.y));
		}
		else if (part == 1)
		{
			float shingles = 0.90 + 0.10 * sin(lp.y * 40.0);
			albedo = primary * shingles;
			spec = 0.10;
		}
		else if (part == 2)
		{
			albedo = accent;
			spec = 0.32;
		}
		else
		{
			float glow = saturate(0.10 + 1.18 * night + 0.76 * dusk + 0.68 * storm);
			albedo = mix(vec3(0.36, 0.50, 0.66), vec3(1.0, 0.84, 0.44), glow);
			emissive = glow * mix(1.05, 1.45, night);
			emissive_col = vec3(1.0, 0.78, 0.36);
		}
	}
	else if (kind == 4)
	{
		// === DESERT PYRAMIDS & OBELISKS ===
		if (part == 0)
		{
			float courses = 0.88 + 0.12 * sin(lp.y * 46.0);
			albedo = mix(primary * 0.84, primary * 1.06, saturate(lp.y)) * courses * (0.92 + 0.10 * fbm_fine);
		}
		else
		{
			albedo = accent;
			spec = 0.38;
		}
	}
	else if (kind == 5)
	{
		// === DISTANT STRIPED MARIO HOT-AIR BALLOON ===
		if (part == 0)
		{
			float ang = atan2(lp.z, lp.x);
			float band = smoothstep(-0.08, 0.08, sin(ang * 6.0));
			float equator = 1.0 - smoothstep(0.08, 0.12, abs(lp.y - 0.58));
			albedo = mix(primary, accent, band);
			albedo = mix(albedo, vec3(0.94, 0.91, 0.84), equator * 0.75);
			// Soft warm burner glow inside balloon at sunset/night
			float burner = saturate(0.10 + 0.78 * night + 0.35 * warm) * smoothstep(0.70, 0.16, lp.y);
			emissive = burner * 0.70;
			emissive_col = vec3(1.0, 0.60, 0.22);
		}
		else
		{
			albedo = vec3(0.46, 0.31, 0.18);
		}
	}
	else if (kind == 11)
	{
		// === REAL 3D ANIMATED HORIZON OCEAN (rolling wave trains, foaming whitecaps & live weather/day-night!) ===
		float sea_energy = 1.0 + 0.85 * storm + 0.40 * WIND;
		float wave_damp = 1.0 - smoothstep(22000.0, 82000.0, dist);
		// 3 multi-directional traveling ocean wave layers (rolling swells + cross-chop + wind ripples)
		vec2 p1 = world.xz * 0.00058 + vec2(sky_time * 0.34, sky_time * 0.22);
		vec2 p2 = vec2(world.x * 0.00125 - world.z * 0.00055, world.z * 0.00125 + world.x * 0.00055) + vec2(-sky_time * 0.48, sky_time * 0.30);
		vec2 p3 = world.xz * 0.00290 + vec2(sky_time * 0.72, -sky_time * 0.52);
		vec3 n1 = water_noise(p1);
		vec3 n2 = water_noise(p2);
		vec3 n3 = water_noise(p3);
		// Traveling directional ocean swell ridges (clearly visible moving waves across the water!)
		float swell_phase = world.x * 0.0016 + world.z * 0.0011 - sky_time * 2.1 + n1.x * 2.2;
		float swell_h = 0.5 + 0.5 * sin(swell_phase);
		float swell_sharp = pow(swell_h, 2.4);
		float swell_slope = cos(swell_phase) * 0.14 * sea_energy;

		vec2 grad = (n1.yz * 0.14 + n2.yz * 0.10 + n3.yz * 0.06) * sea_energy + vec2(swell_slope, swell_slope * 0.68);
		vec3 wn = normalize(vec3(grad.x * wave_damp, 1.0, grad.y * wave_damp));
		float fresnel = 0.07 + 0.89 * pow(1.0 - saturate(dot(wn, view_dir)), 3.8);

		// Compute exact matching sky reflection color (sunny blue / golden sunset / stormy slate / starry night!)
		vec3 sea_sky = mix(sky_horizon, sky_top, 0.24);
		vec2 ray_xz = normalize(ray.xz + vec2_splat(1e-4));
		vec2 sun_xz = normalize(sun_disc.xz + vec2_splat(1e-4));
		float sun_side = dot(ray_xz, sun_xz);
		sea_sky = mix(sea_sky, mix(sea_sky, sky_top * 1.25 + vec3_splat(0.08), 0.62 * (1.0 - smoothstep(-0.9, 0.35, sun_side))), warm);
		vec3 storm_sea_sky = mix(haze_col * 0.58, haze_col * 0.82, snows) * mix(bright, bright * 0.52, night);
		vec3 refl_sky = mix(sea_sky, storm_sea_sky, saturate(storm * 0.90));

		// Deep water body color + sunlit turquoise subsurface glow inside rolling wave crests!
		vec3 deep_day   = vec3(0.022, 0.19, 0.52);
		vec3 deep_storm = mix(vec3(0.045, 0.105, 0.175), vec3(0.028, 0.055, 0.095), night) * mix(bright, 0.7, night);
		vec3 deep_night = vec3(0.012, 0.036, 0.105);
		vec3 deep_col   = mix(mix(deep_day, deep_night, night), deep_storm, storm * 0.88);
		float crest = saturate(swell_sharp * 0.58 + (0.5 + 0.5 * n2.x) * 0.42);
		vec3 sss_col = mix(vec3(0.04, 0.28, 0.36), vec3(0.08, 0.16, 0.20), storm);
		deep_col += sss_col * crest * (1.0 - night * 0.82) * wave_damp * 0.55;

		vec3 sea_col = mix(deep_col, refl_sky * mix(0.94, 0.74, storm), fresnel * 0.76);

		// Animated foaming whitecaps dancing on the tallest moving wave crests (stronger in wind & storms!)
		float cap_thresh = mix(0.76, 0.56, saturate(storm * 0.75 + WIND * 0.55));
		float foam_noise = 0.5 + 0.5 * (n2.x * 0.55 + n3.x * 0.45);
		float whitecap = smoothstep(cap_thresh, cap_thresh + 0.18, crest * (0.68 + 0.48 * foam_noise)) * wave_damp;
		vec3 cap_col = mix(vec3(0.88, 0.94, 0.98), vec3(0.68, 0.74, 0.80), storm * 0.65);
		cap_col = mix(cap_col, vec3(1.0, 0.82, 0.62), warm * 0.55);
		cap_col *= mix(1.0, 0.34, night);
		sea_col = mix(sea_col, cap_col, whitecap * mix(0.58, 0.82, storm));

		// Sparkling Sun & Moon glitter path dancing across the animated 3D waves!
		vec3 rdir = reflect(-view_dir, wn);
		float glint_dir = saturate(dot(rdir, key_dir));
		float sparkle = pow(glint_dir, mix(72.0, 40.0, warm)) * (0.35 + 0.65 * crest) * (1.0 - 0.86 * storm);
		vec3 glint_col = mix(vec3(1.0, 0.94, 0.78), vec3(1.0, 0.66, 0.30), warm);
		glint_col = mix(glint_col, vec3(0.68, 0.80, 1.0), night);
		sea_col += glint_col * sparkle * mix(0.82, 0.46, night) * (0.35 + 0.65 * SHADE);

		// Match playable level haze & dissolve seamlessly into the distant sky horizon!
		vec3 level_haze_col = u_vista[7].rgb;
		float level_haze_dens = u_vista[7].a;
		if (level_haze_dens > 0.0)
		{
			float h_amt = dist * level_haze_dens;
			float lvl_haze = 0.76 * (1.0 - exp(-h_amt * sqrt(h_amt)));
			sea_col = mix(sea_col, level_haze_col, lvl_haze * 0.72);
		}
		float rim_fade = smoothstep(52000.0, 96000.0, dist);
		float rain_veil = saturate(storm * 0.45 * smoothstep(14000.0, 62000.0, dist));
		sea_col = mix(sea_col, refl_sky, saturate(max(rim_fade, rain_veil)));
		gl_FragColor = vec4(saturate(sea_col), 1.0);
		return;
	}
	else if (kind == 16)
	{
		// === DISTANT HORIZON MIGRATORY BIRD FLOCKS (sleek swept-wing V-formations across far mountains & sea!) ===
		float span_t = saturate(abs(lp.x) / 2.16);
		albedo = (part == 3) ? mix(primary, accent, smoothstep(0.40, 0.88, span_t))
		       : (part == 1) ? vec3(0.95, 0.74, 0.26)
		       : (part == 2) ? mix(primary, accent, 0.55) : primary;
		spec = 0.10;
	}
	else
	{
		// === SKY-ONLY CURVED WOODEN MARIO AIRSHIP ===
		if (part == 0)
		{
			float planks = 0.88 + 0.12 * sin(lp.y * 32.0 + lp.x * 4.0);
			albedo = primary * planks;
		}
		else if (part == 1)
		{
			float stripe = 1.0 - smoothstep(0.10, 0.14, abs(lp.y - 0.98));
			albedo = mix(vec3(0.93, 0.90, 0.82), accent, stripe) * (0.94 + 0.06 * fbm_fine);
		}
		else if (part == 2)
		{
			albedo = vec3(0.86, 0.70, 0.28);
			spec = 0.28;
		}
		else
		{
			float glow = saturate(0.16 + 1.10 * night + 0.68 * dusk + 0.60 * storm);
			albedo = mix(vec3(0.36, 0.48, 0.58), vec3(1.0, 0.80, 0.38), glow);
			emissive = glow * mix(1.05, 1.38, night);
		}
	}

	// Natural weather desaturation & wet surface darkening (rainy/overcast scenes tone down naturally!)
	float luma = dot(albedo, vec3(0.299, 0.587, 0.114));
	float overcast_desat = saturate(storm * 0.42 + wetness * 0.16 + cloud_cov * 0.08);
	albedo = mix(albedo, vec3_splat(luma), overcast_desat);
	albedo *= (1.0 - 0.15 * wetness);

	// === EXACT CASTLE-UNIFIED DAY / SUNSET / TWILIGHT / NIGHT / WEATHER LIGHTING ===
	// Uses DAY_LIGHT & SHADE (identical to playable snow/grass!) + sky_under (exact shadow tone!)
	vec3 storm_amb = mix(haze_col * 0.58, haze_col * 0.78, snows) * mix(bright, bright * 0.34, night);
	vec3 sky_fill = mix(sky_under * mix(0.92, 0.48, night), storm_amb, storm * 0.86);
	vec3 ground_fill = mix(sky_under * vec3(0.76, 0.74, 0.64) * mix(0.78, 0.32, night), storm_amb * 0.52, storm * 0.86);

	vec3 ambient = mix(ground_fill, sky_fill, hemi) * mix(0.56, 0.70, storm);
	// Direct light uses exact DAY_LIGHT & SHADE from daytime.c, softening smoothly under clouds & storms
	float cloud_soft = 1.0 - 0.22 * cloud_cov * (1.0 - storm);
	float direct_str = mix(0.84, 0.24, night) * (0.35 + 0.65 * SHADE) * cloud_soft * (1.0 - 0.84 * storm);
	vec3 direct = DAY_LIGHT * wrap_lit * direct_str;
	vec3 lit_col = albedo * (ambient + direct);
	float winter_night = (winter_env > 0.35) ? smoothstep(0.12, 0.85, night) : 0.0;
	// Compensate for snow's ~4x brighter albedo & ACES lift so snowy alpine horizons turn genuinely deep midnight-navy at night!
	if (winter_env > 0.35)
	{
		lit_col *= mix(1.0, 0.28, winter_night);
		float peak_catch = saturate(wrap_lit * 0.7 + hemi * 0.3) * smoothstep(0.18, 0.78, lp.y);
		lit_col += vec3(1.00, 0.54, 0.30) * peak_catch * warm * (1.0 - night) * (1.0 - 0.75 * storm) * 0.28;
		// Whisper-subtle cool moonlight/aurora sheen strictly on the highest ridges at night (never washes out dark silhouettes!)
		float ridge_sheen = smoothstep(0.58, 0.96, lp.y) * (0.35 + 0.65 * ndl) * winter_night * (1.0 - 0.75 * storm);
		lit_col += vec3(0.05, 0.11, 0.18) * ridge_sheen * 0.22;
	}

	// Crisp specular highlight on sunlit snow/roofs (softens under clouds, vanishes in rain & deep winter night)
	if (spec > 0.001)
	{
		vec3 hvec = normalize(view_dir + key_dir);
		lit_col += DAY_LIGHT * pow(saturate(dot(n, hvec)), 34.0) * spec * (1.0 - 0.90 * storm) * (1.0 - mix(0.60, 0.92, winter_night) * night);
	}
	// Warm golden sunset rim / subtle cool silver moonlight rim along ridge silhouettes
	vec3 rim_tint = mix(DAY_LIGHT, vec3(0.54, 0.68, 0.94), night);
	lit_col += rim_tint * rim * mix(0.14, 0.32, warm) * (1.0 - 0.88 * storm) * mix(1.0, mix(0.42, 0.16, winter_night), night);

	// Add warm glowing windows, cabin lanterns & hearth lights
	lit_col += emissive_col * emissive;

	// === EXACT PHYSICAL CONTINUITY WITH PLAYABLE LEVEL HAZE (fs_final.sc u_effects[1]) ===
	// Guarantees anything behind the playable level (dist > level_z) is ALWAYS at least as hazy as
	// the farthest original platform in front of it — in sun, rain, mist, snow, sunset, and night!
	vec3 level_haze_col = u_vista[7].rgb * mix(1.0, 0.34, winter_night);
	float level_haze_dens = u_vista[7].a;
	if (level_haze_dens > 0.0)
	{
		float h_amt = dist * level_haze_dens;
		// Matches fs_final.sc's exact curve, keeping winter-night silhouettes crisp & deep navy instead of washed-out bright blue
		float max_haze = mix(0.84, 0.56, winter_night);
		float lvl_haze = max_haze * (1.0 - exp(-h_amt * sqrt(h_amt)));
		lvl_haze *= (1.0 - 0.65 * saturate(emissive));
		lit_col = mix(lit_col, level_haze_col, lvl_haze);
	}

	// === EXACT SKY.SH-MATCHED AERIAL PERSPECTIVE & WEATHER MIST ===
	// Replicates sky.sh's directional sunset sky & storm darkening pixel-for-pixel!
	float ray_el = saturate(ray.y);
	vec3 sky_grad = mix(sky_horizon, sky_top, smoothstep(0.0, mix(0.42, 0.30, warm), ray_el));
	vec2 ray_xz = normalize(ray.xz + vec2_splat(1e-4));
	vec2 sun_xz = normalize(sun_disc.xz + vec2_splat(1e-4));
	float sun_side = dot(ray_xz, sun_xz);
	// Match sky.sh line 351: sunset glow is warm on the sun side and cool twilight blue on the opposite side!
	sky_grad = mix(sky_grad, mix(sky_grad, sky_top * 1.25 + vec3_splat(0.08), 0.62 * (1.0 - smoothstep(-0.9, 0.35, sun_side))), warm);
	// Extra golden-horizon forward scatter right behind silhouetted ridges facing the setting/rising sun
	float sun_fwd = pow(saturate(dot(ray, sun_disc)), 5.0) * warm * (1.0 - night) * (1.0 - storm);
	sky_grad += vec3(1.0, 0.62, 0.28) * sun_fwd * 0.34;
	// Match sky.sh storm sky darkening (and much darker on snowy & rainy nights!)
	vec3 storm_atmo = mix(haze_col * 0.60, haze_col * 0.84, snows) * mix(bright, bright * 0.52, night);
	storm_atmo *= mix(0.80, 0.94, snows);
	vec3 atmo_col = mix(sky_grad, storm_atmo, saturate(storm * 0.92)) * mix(1.0, 0.38, winter_night);

	// Exponential sky-horizon aerial perspective (layered gently on top of level haze for far peaks & sky haze)
	float fog_scale = mix(105000.0, 26000.0, saturate(storm * 0.92 + wetness * 0.30 + snows * 0.40));
	float d_fog = 1.0 - exp(-max(dist - 16000.0, 0.0) / fog_scale);
	float height_att = mix(1.06, 0.72, smoothstep(0.0, 0.22, ray_el));
	float fog_amt = saturate(d_fog * height_att * mix(0.56, 0.88, storm));

	// Animated valley mist (morning/dawn mist, post-rain mist & thick storm clouds curling around mountain peaks!)
	float mist_drift = vista_fbm(world.xz * 0.00011 + vec2(sky_time * 0.009, -sky_time * 0.006));
	float valley_hum = saturate(storm * 0.90 + wetness * 0.55 + warm * 0.35 + snows * 0.45);
	float base_mist = 0.0;
	if (kind == 0 || kind == 7)
	{
		base_mist = (1.0 - smoothstep(-0.02, 0.28, lp.y)) * mix(0.16, 0.54, valley_hum) * (0.60 + 0.40 * mist_drift);
		// During rain/storms, drifting low rain-cloud banks partially veil the high alpine peaks!
		if (kind == 0 && (storm > 0.05 || wetness > 0.25))
		{
			float cloud_veil = saturate(storm + wetness * 0.35);
			float peak_cloud = smoothstep(0.42, 0.92, lp.y) * smoothstep(0.28, 0.74, mist_drift) * cloud_veil * 0.62;
			base_mist = max(base_mist, peak_cloud);
		}
	}

	// Warm glowing Toad Town & watchtower windows shine cleanly through dusk, rain & night mist!
	float hor_shore = (shore_mist > 0.01) ? (1.0 - smoothstep(0.0, 0.055, sky_lp)) * shore_mist * 0.56 : 0.0;
	// On distant Ocean Archipelago islands (TTM/THI), match the dreamy aerial blue haze of the sea horizon!
	float ocean_haze = (biome_id > 5.5 && kind == 0) ? 0.24 * (1.0 - 0.45 * night) : 0.0;
	float final_fog = saturate(max(max(fog_amt + base_mist + ocean_haze, mist_override), hor_shore));
	final_fog *= (1.0 - 0.72 * saturate(emissive));

	vec3 final_col = mix(lit_col, atmo_col, final_fog);
	// Translucent waterfalls fade softly in heavy storm fog as well so they stay deeply atmospheric
	float final_alpha = (kind == 8) ? (out_alpha * (1.0 - 0.38 * storm)) : 1.0;

	// Soft desert / snow horizon alpha feathering when 3D ocean is not active
	bool is_terrain = (kind == 0 || kind == 7 || kind == 4);
	if (is_terrain && has_3d_sea < 0.5 && clip_lp > -5.0 && sky_lp < clip_lp + 0.08)
	{
		final_alpha = smoothstep(clip_lp, clip_lp + 0.08, sky_lp);
	}

	gl_FragColor = vec4(saturate(final_col), final_alpha);
}
