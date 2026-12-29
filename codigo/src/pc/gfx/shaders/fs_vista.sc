$input v_world, v_direction, v_facing, v_leaf, v_light

#include <bgfx_shader.sh>
#include "scene.sh"
#include "waves.sh"

// Exact live atmospheric uniforms passed directly from gfx_bgfx_draw_sky():
// [0]: sky_horizon.rgb + night (0..1)
// [1]: sky_top.rgb     + storm (0..1)
// [2]: sun_light.rgb   + warm  (sunrise/sunset 0..1)
// [3]: haze_col.rgb    + snows (0..1)
// [4]: moon_dir.xyz    + bright (day/sky brightness)
// [5]: wetness, cloud_cover, sky_time, biome
uniform vec4 u_vista[6];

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
	int kind = int(v_facing.w + 0.5);
	vec3 primary = v_leaf.rgb;
	float extra = v_leaf.a;
	vec3 accent = v_light.rgb;

	vec3 sky_horizon = u_vista[0].rgb;
	float night      = u_vista[0].a;
	vec3 sky_top     = u_vista[1].rgb;
	float storm      = u_vista[1].a;
	vec3 sun_col     = u_vista[2].rgb;
	float warm       = u_vista[2].a;
	vec3 haze_col    = u_vista[3].rgb;
	float snows      = u_vista[3].a;
	vec3 moon_dir    = normalize(u_vista[4].xyz + vec3(0.0, 1e-4, 0.0));
	float bright     = u_vista[4].a;
	float wetness    = u_vista[5].x;
	float sky_time   = u_vista[5].z;
	float biome_id   = u_vista[5].w;
	float winter_env = max(snows, (biome_id > 3.5 && biome_id < 4.5) ? 0.85 : 0.0);

	vec3 ray = normalize(world - CAMERA);
	vec3 view_dir = -ray;
	vec3 sun_dir = normalize(SUN);
	// Smoothly transition primary key light from Sun (day/sunset) to real Moon direction (night)
	vec3 key_dir = normalize(mix(sun_dir, moon_dir, smoothstep(0.35, 0.78, night)));
	float ndl = saturate(dot(n, key_dir));
	float wrap_lit = mix(0.36 + 0.64 * ndl, 0.58 + 0.42 * ndl, storm);
	float hemi = 0.5 + 0.5 * n.y;
	float rim = pow(1.0 - saturate(dot(n, view_dir)), 3.2) * saturate(dot(ray, sun_dir) * 0.5 + 0.5);

	// World-space organic multi-scale noise (adds crisp distant meadow, tree-tuft & rock-face texture!)
	float fbm_macro  = vista_fbm(world.xz * 0.00018);
	float fbm_fine   = vista_fbm(world.xz * 0.00078 + vec2(world.y * 0.00035, -world.y * 0.00025));
	float fbm_detail = vista_fbm(world.xz * 0.0028 + vec2(-world.y * 0.0008, world.y * 0.0006));

	vec3 albedo = primary;
	float emissive = 0.0;
	vec3 emissive_col = vec3(1.0, 0.80, 0.40);
	float spec = 0.0;
	float mist_override = 0.0;

	if (kind == 0)
	{
		// === FAR SCULPTED ALPINE MOUNTAINS (craggy rock ribs, pine valleys & wind-sculpted snow) ===
		float elev = saturate(lp.y);
		float slope_flat = smoothstep(0.34, 0.78, n.y);
		// Stratified alpine granite with dramatic dark rock gullies & crevices
		float rock_strata = 0.78 + 0.22 * sin(world.y * 0.0075 + fbm_macro * 5.5);
		vec3 cliff_col = accent * rock_strata * mix(0.72, 1.14, fbm_fine * 0.65 + fbm_detail * 0.35);
		vec3 forest_col = primary * mix(0.68, 1.16, fbm_detail * 0.55 + fbm_fine * 0.45);
		// Wooded pine tree-line along lower third, craggy bare rock cliffs above
		float tree_line = (1.0 - smoothstep(0.22, 0.56, elev + (fbm_macro - 0.5) * 0.20)) * smoothstep(0.28, 0.64, n.y);
		albedo = mix(cliff_col, forest_col, tree_line);

		// Organic wind-blown snow on upper crests & ledges (steep granite cliffs show dark ribs through the snow!)
		float snow_strength = max(extra, snows * 1.45);
		if (snow_strength > 0.05)
		{
			float snow_line = (snow_strength > 1.5) ? 0.22 : mix(0.74, 0.54, saturate(snow_strength));
			float drift = (fbm_macro - 0.5) * 0.24 + (fbm_fine - 0.5) * 0.12;
			float height_snow = smoothstep(snow_line + drift - 0.08, snow_line + drift + 0.12, elev);
			float ledge_snow = smoothstep(0.42, 0.76, n.y + (fbm_detail - 0.5) * 0.22);
			float snow_mask = saturate(height_snow * mix(ledge_snow, 1.0, smoothstep(0.88, 0.99, elev)));
			// Subtle cool blue-white snow shadow contrast so peaks read as sculpted 3D alpine rock, not flat paper!
			vec3 snow_col = mix(vec3(0.76, 0.84, 0.94), vec3(0.96, 0.98, 1.0), slope_flat * 0.6 + fbm_detail * 0.4);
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
			float dusk = saturate(1.0 - sun_dir.y * 2.4) * (1.0 - night);
			float glow = saturate(0.08 + 1.05 * night + 0.72 * dusk + 0.68 * storm);
			albedo = mix(vec3(0.34, 0.48, 0.60), vec3(1.0, 0.84, 0.46), glow);
			emissive = glow * 1.25;
			emissive_col = vec3(1.0, 0.78, 0.36);
		}
		else if (part == 5)
		{
			// Soft wispy chimney smoke blending gently into the atmosphere
			albedo = mix(vec3(0.84, 0.86, 0.90), vec3(0.55, 0.58, 0.64), storm);
			mist_override = saturate(0.45 + (lp.y - 1.45) * 0.95);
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
			float dusk = saturate(1.0 - sun_dir.y * 2.4) * (1.0 - night);
			float glow = saturate(0.10 + 1.08 * night + 0.70 * dusk + 0.65 * storm);
			albedo = mix(vec3(0.32, 0.44, 0.56), vec3(1.0, 0.82, 0.42), glow);
			emissive = glow * 1.20;
			emissive_col = vec3(1.0, 0.76, 0.34);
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
		else if (part == 3)
		{
			albedo = vec3(0.42, 0.27, 0.16);
		}
		else if (part == 6)
		{
			// Animated frothy waterfall that tapers & dissolves smoothly into mist near its bottom!
			float flow = 0.5 + 0.5 * sin(lp.y * 19.0 + sky_time * 6.0 + lp.x * 11.0);
			float foam = smoothstep(0.38, 0.88, flow);
			albedo = mix(vec3(0.42, 0.76, 0.94), vec3(0.94, 0.98, 1.0), foam * 0.72);
			emissive = 0.12 * (1.0 - 0.70 * night) * (1.0 - 0.60 * storm);
			emissive_col = vec3(0.78, 0.92, 1.0);
			// Dissolve smoothly into atmospheric sky mist along the lower half of the fall!
			mist_override = smoothstep(-0.35, -1.35, lp.y);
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
			float dusk = saturate(1.0 - sun_dir.y * 2.4) * (1.0 - night);
			float glow = saturate(0.22 + 1.00 * night + 0.65 * dusk + 0.55 * storm);
			albedo = mix(vec3(0.42, 0.52, 0.60), vec3(1.0, 0.80, 0.38), glow);
			emissive = glow * 1.15;
		}
	}

	// Natural rain/storm desaturation & wet surface darkening (prevents "bright stickers" in storms!)
	float luma = dot(albedo, vec3(0.299, 0.587, 0.114));
	albedo = mix(albedo, vec3_splat(luma), storm * 0.36);
	albedo *= (1.0 - 0.12 * wetness);

	// === TRUE LIVE ATMOSPHERE-COUPLED LIGHTING (Day / Sunset / Storm / Rain / Snow / Night) ===
	// Exact sky-matched overcast/clear/sunset/night ambient hemisphere
	vec3 clear_sky_amb = mix(mix(vec3(0.56, 0.72, 0.96), vec3(0.82, 0.58, 0.46), warm), vec3(0.11, 0.16, 0.30), night);
	vec3 storm_sky_amb = mix(haze_col * 0.66, haze_col * 0.84, snows) * mix(bright, bright * 0.70, night);
	vec3 sky_fill = mix(clear_sky_amb, storm_sky_amb, storm * 0.88);

	vec3 clear_gnd_amb = mix(mix(vec3(0.42, 0.44, 0.34), vec3(0.38, 0.26, 0.34), warm), vec3(0.06, 0.09, 0.17), night);
	vec3 storm_gnd_amb = storm_sky_amb * 0.62;
	vec3 ground_fill = mix(clear_gnd_amb, storm_gnd_amb, storm * 0.88);

	vec3 ambient = mix(ground_fill, sky_fill, hemi) * mix(0.52, 0.72, storm);
	// Direct sunlight drops sharply in overcast/rain so rainy landscapes have moody soft shading!
	float direct_str = mix(0.86, 0.26, night) * (1.0 - 0.80 * storm);
	vec3 direct = sun_col * wrap_lit * direct_str;
	vec3 lit_col = albedo * (ambient + direct);

	// Soft specular highlight only when not overcast/stormy
	if (spec > 0.001)
	{
		vec3 hvec = normalize(view_dir + key_dir);
		lit_col += sun_col * pow(saturate(dot(n, hvec)), 32.0) * spec * (1.0 - 0.88 * storm) * (1.0 - 0.55 * night);
	}
	// Delicate golden/silver atmospheric rim light along ridges facing the sun/moon
	lit_col += sun_col * rim * mix(0.16, 0.30, warm) * (1.0 - 0.85 * storm) * (1.0 - 0.70 * night);

	// Add warm glowing windows, chimney hearth light & balloon burners
	lit_col += emissive_col * emissive;

	// === EXACT SKY-MATCHED AERIAL PERSPECTIVE & DRIFTING VALLEY/STORM MIST ===
	// Matches sky.sh's exact live horizon + zenith + sunset glow + storm cloud darkening!
	float ray_el = saturate(ray.y);
	vec3 sky_grad = mix(sky_horizon, sky_top, smoothstep(0.0, 0.34, ray_el));
	float sun_align = saturate(dot(normalize(vec3(ray.x, 0.0, ray.z) + vec3(1e-4, 0.0, 0.0)),
	                               normalize(vec3(sun_dir.x, 0.0, sun_dir.z) + vec3(1e-4, 0.0, 0.0))));
	sky_grad = mix(sky_grad, mix(sky_grad, vec3(1.0, 0.68, 0.38), 0.38 * pow(sun_align, 2.2)), warm * (1.0 - night));
	// During rain/storm, sky.sh darkens toward HAZE * 0.72 and rain_clouds (~0.32..0.52 * bright)
	vec3 storm_atmo = mix(haze_col * 0.64, haze_col * 0.86, snows) * mix(bright, bright * 0.72, night);
	storm_atmo *= mix(0.82, 0.94, snows);
	vec3 atmo_col = mix(sky_grad, storm_atmo, saturate(storm * 0.90));

	// Physically-inspired exponential aerial fog (seamless transition from Castle lawn -> hills -> far peaks!)
	float fog_scale = mix(82000.0, 24000.0, saturate(storm * 0.92 + wetness * 0.25 + snows * 0.35));
	float d_fog = 1.0 - exp(-max(dist - 14500.0, 0.0) / fog_scale);
	// Slightly denser aerial perspective near the ground, clearer high up
	float height_att = mix(1.08, 0.76, smoothstep(0.0, 0.22, ray_el));
	float fog_amt = saturate(d_fog * height_att * mix(0.68, 0.94, storm));

	// Soft animated valley mist hugging mountain bases + low rain-clouds curling around peaks in storms!
	float mist_drift = vista_fbm(world.xz * 0.00011 + vec2(sky_time * 0.009, -sky_time * 0.006));
	float base_mist = 0.0;
	if (kind == 0 || kind == 7)
	{
		base_mist = (1.0 - smoothstep(-0.02, 0.28, lp.y)) * mix(0.24, 0.48, storm) * (0.65 + 0.35 * mist_drift);
		// During heavy rain/storm, wispy cloud veils also drift across high alpine mountain peaks!
		if (kind == 0 && storm > 0.05)
		{
			float peak_cloud = smoothstep(0.48, 0.95, lp.y) * smoothstep(0.32, 0.74, mist_drift) * storm * 0.52;
			base_mist = max(base_mist, peak_cloud);
		}
	}

	// Warm glowing windows & lights pierce softly through night/dusk/rain fog!
	float final_fog = saturate(max(fog_amt + base_mist, mist_override));
	final_fog *= (1.0 - 0.65 * saturate(emissive));

	vec3 final_col = mix(lit_col, atmo_col, final_fog);
	gl_FragColor = vec4(saturate(final_col), 1.0);
}
