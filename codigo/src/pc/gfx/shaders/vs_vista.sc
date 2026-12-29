$input a_position, a_normal, i_data0, i_data1, i_data2, i_data3
$output v_world, v_direction, v_facing, v_leaf, v_light

#include <bgfx_shader.sh>
#include "scene.sh"

// True 3D "World Beyond" & Living 3D Wildlife vertex shader.
// IMPORTANT: Single-exit main() with NO early return (bgfx Metal optimizer drops outputs before early returns!).
void main()
{
	vec3 pos = i_data0.xyz;
	float scale_xz = i_data0.w;
	float scale_y = i_data1.x;
	float yaw = i_data1.y;
	float bob_amp = i_data1.z;
	float bob_phase = i_data1.w;
	float part = a_position.w;
	float kind = i_data2.w;

	float cy = cos(yaw);
	float sy = sin(yaw);
	vec3 lp = a_position.xyz;
	vec3 ln = a_normal.xyz;

	vec3 world;
	vec3 rot_n;
	vec4 clip_pos;
	float extra_y = 0.0;

	if (kind > 11.5)
	{
		// === LIVING 3D WILDLIFE: ANIMATED BIRDS (kind == 12) & NIGHT BATS (kind == 13) ===
		// Rendered inside the main 3D SM64 scene pass with exact to_clip(world) depth occlusion!
		bool is_bat = (kind > 12.5);
		float scale = scale_xz;
		float flap_freq = abs(scale_y);     // i_data1.x: wingbeat frequency (rad/s); negative = ground pecker!
		bool can_peck = (scale_y < 0.0);
		float bank = bob_amp;               // i_data1.z: aerodynamic roll angle into turns (rad)
		float phase = bob_phase;            // i_data1.w: individual wingbeat phase
		float raw_glide = i_data3.w;        // >= 0: flying glide ratio; < 0: perched amount (-1 = fully perched!)
		float perch = saturate(-raw_glide); // 0 = flying, 1 = perched with folded wings
		float glide_ratio = saturate(raw_glide);

		if (!is_bat)
		{
			// 1. Flying wingbeat & flap-then-glide cycle
			float glide_cyc = sin(TIME_NOW * 0.58 + phase * 1.43);
			float flap_env = mix(1.0, smoothstep(-0.32, 0.28, glide_cyc), glide_ratio) * (1.0 - perch);
			float flap_phase = TIME_NOW * flap_freq + phase;

			if (part > 3.5 && part < 4.5)
			{
				// Little 3D bird legs/feet (part == 4): visible & grounded when perched/hopping, tucked in flight!
				vec3 fly_leg = vec3(lp.x * 0.5, -0.06, -0.35);
				lp = mix(fly_leg, lp, perch);
			}
			else if (part > 2.5 && part < 3.5)
			{
				// Articulated 3D swept wings (part == 3): flap/glide in flight, fold neatly along plump sides when perched!
				float span = saturate((abs(lp.x) - 0.14) / 1.72);
				float beat = sin(flap_phase - span * 0.78);
				float dihedral = (1.0 - flap_env) * (1.0 - perch) * 0.16 * span;
				float dy = beat * 0.68 * flap_env * pow(span, 1.12) + dihedral;
				vec3 fly_p = vec3(
					lp.x * (1.0 - 0.10 * saturate(dy * dy)),
					lp.y + dy,
					lp.z - 0.08 * cos(flap_phase - span * 0.60) * span * flap_env
				);
				vec3 fold_p = vec3(
					sign(lp.x) * (0.28 + 0.09 * (1.0 - span * 0.55)),
					0.08 - 0.10 * span + lp.y * 0.55,
					0.12 - 0.80 * span + lp.z * 0.22
				);
				lp = mix(fly_p, fold_p, perch);
				ln = normalize(ln + vec3(-sign(lp.x) * beat * 0.42 * flap_env, 0.12 * (1.0 - perch), 0.0));
			}
			else
			{
				// Body (0), beak (1), fan tail (2) & 3D glossy eyes (5): subtle aerodynamic recoil in flight
				lp.y -= sin(flap_phase) * 0.055 * flap_env;
				if (part > 1.5 && part < 2.5)
				{
					lp.y += sin(flap_phase - 0.90) * 0.045 * flap_env - perch * 0.16 * saturate(-lp.z - 0.40);
				}
			}

			// 2. Cute Mario-style perched/walking posture: upright plump chest, curious head glances & ground pecking!
			if (perch > 0.01)
			{
				float peck_wave = can_peck ? pow(max(sin(TIME_NOW * 1.95 + phase * 1.3), 0.0), 10.0) : 0.0;
				float peck_double = can_peck ? pow(max(sin(TIME_NOW * 1.95 + phase * 1.3 - 0.40), 0.0), 10.0) : 0.0;
				float peck = saturate(peck_wave + peck_double * 0.85) * perch;

				// Keep legs (part == 4) planted firmly while body/head/eyes/beak pitch & peck above them!
				float body_mask = (part > 3.5 && part < 4.5) ? 0.0 : 1.0;
				float pitch = (0.28 - 0.92 * peck) * perch * body_mask;
				float cp = cos(pitch);
				float sp = sin(pitch);
				vec3 pp = vec3(lp.x, lp.y * cp + lp.z * sp + (0.34 - 0.16 * peck) * perch * body_mask, -lp.y * sp + lp.z * cp);
				vec3 pn = vec3(ln.x, ln.y * cp + ln.z * sp, -ln.y * sp + ln.z * cp);

				// Curious side-to-side head glance (head, crest, beak & 3D eyes: z > 0.28 or part == 5)
				float head_w = max(smoothstep(0.26, 0.44, lp.z), (part > 4.5 ? 1.0 : 0.0)) * perch * (1.0 - peck) * body_mask;
				if (head_w > 0.01)
				{
					float glance = sin(TIME_NOW * 1.45 + phase * 2.1) * 0.36 * head_w;
					float cg = cos(glance);
					float sg = sin(glance);
					float hz = pp.z - 0.34;
					float rx = pp.x * cg + hz * sg;
					float rz = 0.34 - pp.x * sg + hz * cg;
					pp.x = rx;
					pp.z = rz;
				}
				lp = pp;
				ln = normalize(pn + vec3(0.0, 1e-5, 0.0));
			}
		}
		else
		{
			// Nocturnal 3D Bat: energetic fluttering wings in flight, wrapped cloak when perched in trees!
			float flutter_var = 0.32 * sin(TIME_NOW * 2.15 + phase * 2.3);
			float flap_phase = TIME_NOW * flap_freq + phase + flutter_var;
			float flap_env = mix(1.0, 0.38 + 0.62 * smoothstep(-0.52, 0.16, sin(TIME_NOW * 1.15 + phase * 1.7)), glide_ratio) * (1.0 - perch);

			if (part > 1.5)
			{
				float span = saturate((abs(lp.x) - 0.08) / 1.50);
				float beat = sin(flap_phase - span * 0.88);
				float dy = beat * 0.82 * flap_env * pow(span, 1.06);
				vec3 fly_p = vec3(
					lp.x * (1.0 - 0.15 * saturate(dy * dy)),
					lp.y + dy,
					lp.z + 0.11 * cos(flap_phase - span * 0.68) * span * flap_env
				);
				// Wrapped resting bat cloak when perched/hanging in shadows
				vec3 wrap_p = vec3(
					sign(lp.x) * (0.14 + 0.12 * (1.0 - span * 0.7)),
					-0.12 * span + lp.y * 0.35,
					0.06 - 0.32 * span
				);
				lp = mix(fly_p, wrap_p, perch);
				ln = normalize(ln + vec3(-sign(lp.x) * beat * 0.48 * flap_env, 0.10 * (1.0 - perch), 0.0));
			}
			else
			{
				lp.y -= sin(flap_phase) * 0.075 * flap_env;
			}
		}

		// Aerodynamic banking roll around local forward axis (+Z), then uniform scale & yaw
		float cb = cos(bank);
		float sb = sin(bank);
		vec3 bp = vec3(lp.x * cb - lp.y * sb, lp.x * sb + lp.y * cb, lp.z);
		vec3 bn = vec3(ln.x * cb - ln.y * sb, ln.x * sb + ln.y * cb, ln.z);
		vec3 scaled_w = bp * scale;
		vec3 rot_pw = vec3(scaled_w.x * cy + scaled_w.z * sy, scaled_w.y, -scaled_w.x * sy + scaled_w.z * cy);
		rot_n = normalize(vec3(bn.x * cy + bn.z * sy, bn.y, -bn.x * sy + bn.z * cy) + vec3(0.0, 1e-5, 0.0));
		world = pos + rot_pw;
		clip_pos = to_clip(world);
	}
	else
	{
		// === WORLD BEYOND DISTANT 3D SCENERY ===
		// Gentle living micro-motion for chimney smoke puffs (kind == 1, part == 5)
		if (kind > 0.5 && kind < 1.5 && part > 4.5 && part < 5.5)
		{
			float rise = max(lp.y - 1.38, 0.0);
			float phase = TIME_NOW * 1.15 + i_data3.w * 1.7 + rise * 4.5;
			lp.x += sin(phase) * 0.045 * rise + WIND * 0.06 * rise;
			lp.z += cos(phase * 0.83) * 0.035 * rise;
			lp.y += sin(TIME_NOW * 0.85 + i_data3.w) * 0.03 * rise;
		}
		// Subtle breeze flutter on watchtower pennant flags (kind == 2, part == 2, top finial)
		else if (kind > 1.5 && kind < 2.5 && part > 1.5 && part < 2.5 && lp.y > 2.24)
		{
			lp.z += sin(TIME_NOW * 3.6 + lp.x * 14.0 + pos.x * 0.001) * 0.025 * max(lp.x, 0.0);
		}
		// Gentle natural wind drift on the falling lower spray of translucent waterfalls (kind == 8)
		else if (kind > 7.5 && kind < 8.5)
		{
			float fall = saturate((0.14 - lp.y) / 2.55);
			float sway = fall * fall * (0.08 + 0.14 * WIND);
			lp.x += sin(TIME_NOW * 1.45 + lp.y * 2.2 + bob_phase) * sway;
			lp.z += cos(TIME_NOW * 1.10 + lp.y * 1.8 + bob_phase) * sway * 0.55;
		}

		vec3 scaled = vec3(lp.x * scale_xz, lp.y * scale_y, lp.z * scale_xz);
		vec3 rot_p = vec3(scaled.x * cy + scaled.z * sy, scaled.y, -scaled.x * sy + scaled.z * cy);
		vec3 inv_n = vec3(ln.x / max(scale_xz, 1.0), ln.y / max(scale_y, 1.0), ln.z / max(scale_xz, 1.0));
		rot_n = normalize(vec3(inv_n.x * cy + inv_n.z * sy, inv_n.y, -inv_n.x * sy + inv_n.z * cy) + vec3(0.0, 1e-5, 0.0));

		float bob = bob_amp * sin(TIME_NOW * 0.65 + bob_phase);
		world = pos + rot_p + vec3(0.0, bob, 0.0);

		// Gentle living 3D ocean swells on VISTA_MESH_SEA (kind == 11), tapering smoothly to 0 at the far horizon
		if (kind > 10.5 && kind < 11.5)
		{
			float r_sea = length(lp.xz);
			float swell_env = smoothstep(0.02, 0.14, r_sea) * (1.0 - smoothstep(0.55, 0.94, r_sea));
			float w_amp = (48.0 + 75.0 * WIND) * swell_env;
			float s1 = sin(world.x * 0.00055 + world.z * 0.00038 - TIME_NOW * 1.35);
			float s2 = cos(world.x * 0.00042 - world.z * 0.00062 - TIME_NOW * 1.05);
			world.y += (s1 * 0.62 + s2 * 0.38) * w_amp;
		}

		// Dedicated far-distance 3D perspective projection (near=250, far=115000)
		vec3 v = seen(world - CAMERA);
		float v_near = 250.0;
		float v_far = 115000.0;
		float z = v_far * (v.z - v_near) / (v_far - v_near);
		clip_pos = vec4(v.x / (TAN_HALF_FOV * ASPECT), v.y / TAN_HALF_FOV, HOMOGENEOUS > 0.5 ? 2.0 * z - v.z : z, v.z);
		extra_y = v.y / (max(v.z, 1.0) * TAN_HALF_FOV);
	}

	gl_Position = clip_pos;
	v_world = vec4(world, part);
	v_direction = vec4(lp, length(world - CAMERA));
	v_facing = vec4(rot_n, kind);
	v_leaf = vec4(i_data2.rgb, i_data3.w);
	v_light = vec4(i_data3.rgb, extra_y);
}
