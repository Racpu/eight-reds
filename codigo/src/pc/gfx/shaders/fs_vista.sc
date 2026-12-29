$input v_world, v_direction, v_facing, v_leaf, v_light

#include <bgfx_shader.sh>
#include "scene.sh"

uniform vec4 u_vista[2]; // [0]: horizonFogRgb + night(0..1); [1]: sunLightRgb + storm(0..1)

// Procedural crisp Mario-universe shading for 3D "World Beyond" landmarks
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

	vec3 fog_col = u_vista[0].rgb;
	float night = u_vista[0].a;
	vec3 sun_col = u_vista[1].rgb;
	float storm = u_vista[1].a;

	vec3 view_dir = normalize(CAMERA - world);
	vec3 sun_dir = normalize(SUN);
	float ndl = saturate(dot(n, sun_dir));
	float wrap_lit = 0.44 + 0.56 * ndl;
	float hemi = 0.5 + 0.5 * n.y;
	float rim = pow(1.0 - saturate(dot(n, view_dir)), 3.0) * saturate(dot(-view_dir, sun_dir) * 0.5 + 0.5);

	vec3 albedo = primary;
	float emissive = 0.0;
	vec3 emissive_col = vec3(1.0, 0.80, 0.38);
	float spec = 0.0;

	if (kind == 0)
	{
		// Iconic 3D Super Mario rounded hills & snow-capped peaks
		if (part == 0)
		{
			float ang = atan2(lp.z, lp.x);
			float stripes = 0.93 + 0.07 * sin(ang * 12.0);
			float elev = saturate(lp.y);
			albedo = mix(primary * 0.78, primary * 1.12, elev) * stripes;
			// Earth/cliff skirt around the very base
			float cliff = 1.0 - smoothstep(0.06, 0.22, elev);
			albedo = mix(albedo, accent, cliff * 0.55);
			// Crisp snow cap on high peaks & snow stages (extra > 0.5)
			if (extra > 0.5)
			{
				float snow_line = (extra > 1.5) ? 0.26 : 0.64;
				float wobble = 0.05 * sin(ang * 5.0 + 1.2) + 0.03 * cos(ang * 9.0);
				float snow = smoothstep(snow_line + wobble - 0.06, snow_line + wobble + 0.08, elev);
				albedo = mix(albedo, vec3(0.92, 0.96, 1.0), snow);
				spec = snow * 0.18;
			}
		}
		else if (part == 1)
		{
			// Stylized Mario round-crown hilltop trees
			albedo = mix(accent * 0.75, accent * 1.18, saturate(0.5 + 0.5 * n.y));
		}
		else
		{
			albedo = vec3(0.42, 0.27, 0.16);
		}
	}
	else if (kind == 1)
	{
		// 3D Toad Town Mushroom House
		if (part == 0)
		{
			// Cozy warm cream plaster wall with stone plinth at base
			albedo = mix(vec3(0.76, 0.72, 0.66), vec3(0.97, 0.93, 0.84), smoothstep(0.05, 0.22, lp.y));
		}
		else if (part == 1)
		{
			// Wooden door & roof underside
			albedo = vec3(0.54, 0.34, 0.18);
		}
		else if (part == 2)
		{
			// Iconic mushroom cap roof with crisp procedural 3D white polka dots!
			vec3 cap_dir = normalize(vec3(lp.x, max(lp.y - 0.52, -0.15), lp.z));
			float dot_mask = 0.0;
			// Top center spot
			dot_mask = max(dot_mask, 1.0 - smoothstep(0.30, 0.36, length(cap_dir - vec3(0.0, 1.0, 0.0))));
			// 5 evenly spaced iconic white polka dots around the mushroom dome
			for (int k = 0; k < 5; k++)
			{
				float a = float(k) * 1.256637 + 0.3;
				vec3 spot = normalize(vec3(cos(a) * 0.84, 0.42, sin(a) * 0.84));
				dot_mask = max(dot_mask, 1.0 - smoothstep(0.28, 0.34, length(cap_dir - spot)));
			}
			albedo = mix(primary, vec3(0.98, 0.97, 0.94), dot_mask);
			spec = 0.12;
		}
		else if (part == 3)
		{
			// Cute brick chimney
			albedo = vec3(0.76, 0.40, 0.28);
		}
		else
		{
			// Cozy glowing windows (sky-tinted glass by day, warm amber glow at sunset & night)
			float glow = saturate(0.28 + 0.95 * night + 0.45 * (1.0 - saturate(sun_dir.y * 2.2)));
			albedo = mix(vec3(0.60, 0.78, 0.92), vec3(1.0, 0.86, 0.44), glow);
			emissive = glow * 1.15;
		}
	}
	else if (kind == 2)
	{
		// 3D Mushroom Kingdom Castle Watchtower / Fortress Turret
		if (part == 0)
		{
			// Coursed white castle masonry blocks
			float ang = atan2(lp.z, lp.x);
			float courses = 0.93 + 0.07 * sin(lp.y * 26.0) * cos(ang * 8.0);
			albedo = vec3(0.90, 0.91, 0.94) * courses;
		}
		else if (part == 1)
		{
			// Steep conical castle turret roof with tile bands
			float tiles = 0.90 + 0.10 * sin(lp.y * 34.0);
			albedo = primary * tiles;
			spec = 0.10;
		}
		else if (part == 2)
		{
			// Golden spire finial & pennant flag
			albedo = accent;
			spec = 0.35;
		}
		else
		{
			// Glowing arched castle windows
			float glow = saturate(0.25 + 1.0 * night + 0.40 * (1.0 - saturate(sun_dir.y * 2.2)));
			albedo = mix(vec3(0.55, 0.72, 0.88), vec3(1.0, 0.80, 0.36), glow);
			emissive = glow * 1.10;
		}
	}
	else if (kind == 3)
	{
		// 3D Floating Sky Island with rocky underside, grass/snow cap, trees & animated waterfall
		if (part == 0)
		{
			// Faceted cliff rock underside with strata
			float strata = 0.86 + 0.14 * sin(lp.y * 24.0 + lp.x * 3.0);
			albedo = accent * strata * mix(0.68, 1.05, saturate(lp.y + 0.85));
		}
		else if (part == 1)
		{
			// Lush rounded Mario grass (or snow) cap
			albedo = mix(primary * 0.86, primary * 1.12, saturate(0.5 + 0.5 * n.y));
		}
		else if (part == 2)
		{
			// Trees or mini sky-tower roof on the floating island
			albedo = mix(primary * 0.74, primary * 1.16, saturate(0.5 + 0.5 * n.y));
		}
		else if (part == 3)
		{
			albedo = vec3(0.46, 0.28, 0.16);
		}
		else if (part == 6)
		{
			// Animated sparkling waterfall ribbon streaming off the floating island!
			float flow = 0.5 + 0.5 * sin(lp.y * 18.0 + TIME_NOW * 6.5 + lp.x * 9.0);
			float foam = smoothstep(0.45, 0.92, flow);
			albedo = mix(vec3(0.32, 0.74, 0.98), vec3(0.92, 0.98, 1.0), foam * 0.65);
			emissive = 0.18 * (1.0 - 0.65 * night);
			emissive_col = vec3(0.75, 0.93, 1.0);
		}
		else
		{
			albedo = vec3(0.95, 0.92, 0.86);
		}
	}
	else if (kind == 4)
	{
		// 3D Desert Pyramid & Sandstone Obelisk
		if (part == 0)
		{
			float steps = 0.90 + 0.10 * sin(lp.y * 42.0);
			albedo = mix(primary * 0.86, primary * 1.08, saturate(lp.y)) * steps;
		}
		else
		{
			// Gleaming golden pyramid apex
			albedo = accent;
			spec = 0.45;
		}
	}
	else if (kind == 5)
	{
		// 3D Striped Mario Hot-Air Balloon
		if (part == 0)
		{
			float ang = atan2(lp.z, lp.x);
			float band = smoothstep(-0.08, 0.08, sin(ang * 5.0));
			float equator = 1.0 - smoothstep(0.10, 0.14, abs(lp.y - 0.52));
			albedo = mix(primary, accent, band);
			albedo = mix(albedo, vec3(0.98, 0.96, 0.90), equator * 0.85);
			// Warm internal flame glow inside balloon at sunset & night
			float burner = saturate(0.15 + 0.75 * night) * smoothstep(0.65, 0.12, lp.y);
			emissive = burner * 0.75;
			emissive_col = vec3(1.0, 0.62, 0.24);
		}
		else
		{
			albedo = vec3(0.55, 0.36, 0.19);
		}
	}
	else
	{
		// 3D Mario Wooden Sky Airship
		if (part == 0)
		{
			float planks = 0.90 + 0.10 * sin(lp.y * 28.0);
			albedo = primary * planks;
		}
		else if (part == 1)
		{
			// Billowing canvas sail with bold red/gold center stripe
			float stripe = 1.0 - smoothstep(0.14, 0.18, abs(lp.y - 0.58));
			albedo = mix(vec3(0.97, 0.94, 0.86), accent, stripe);
		}
		else if (part == 2)
		{
			// Brass/gold trim & prow
			albedo = vec3(0.96, 0.78, 0.26);
			spec = 0.35;
		}
		else
		{
			// Warm cabin portholes
			float glow = saturate(0.35 + 0.95 * night);
			albedo = vec3(1.0, 0.82, 0.38);
			emissive = glow * 1.15;
		}
	}

	// Crisp Nintendo-style daylight + hemisphere bounce + sunset rim + night moonlight
	vec3 sky_fill = mix(vec3(0.58, 0.74, 0.98), vec3(0.16, 0.22, 0.42), night);
	vec3 ground_fill = mix(vec3(0.62, 0.56, 0.46), vec3(0.12, 0.16, 0.26), night);
	vec3 ambient = mix(ground_fill, sky_fill, hemi) * 0.48;
	vec3 direct = sun_col * wrap_lit * mix(0.88, 0.34, night) * (1.0 - 0.42 * storm);
	vec3 lit_col = albedo * (ambient + direct);

	// Subtle specular glint on snow caps, roofs & golden spires
	if (spec > 0.001)
	{
		vec3 hvec = normalize(view_dir + sun_dir);
		lit_col += sun_col * pow(saturate(dot(n, hvec)), 28.0) * spec * (1.0 - storm);
	}
	// Warm atmospheric rim light near the sun
	lit_col += sun_col * rim * 0.18 * (1.0 - 0.75 * storm) * (1.0 - 0.65 * night);

	// Add warm emissive windows / cabin lights / waterfall shimmer
	lit_col += emissive_col * emissive;

	// Natural aerial perspective haze into the sky horizon (never looking pasted-on)
	float fog_amt = saturate((dist - 10500.0) / 36000.0);
	fog_amt = saturate(fog_amt * mix(0.52, 0.88, storm) * (1.0 - 0.55 * saturate(emissive)));
	// Soft ground-level mist veil along the bottom of very tall hills
	float base_mist = (kind == 0) ? (1.0 - smoothstep(-0.02, 0.18, lp.y)) * 0.28 : 0.0;
	vec3 final_col = mix(lit_col, fog_col, saturate(fog_amt + base_mist));

	gl_FragColor = vec4(saturate(final_col), 1.0);
}
