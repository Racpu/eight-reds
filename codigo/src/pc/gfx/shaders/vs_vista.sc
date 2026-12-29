$input a_position, a_normal, i_data0, i_data1, i_data2, i_data3
$output v_world, v_direction, v_facing, v_leaf, v_light

#include <bgfx_shader.sh>
#include "scene.sh"

// True 3D "World Beyond" & Living Odyssey-Style 3D Wildlife vertex shader.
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
	vec4 out_leaf = vec4(i_data2.rgb, i_data3.w);
	float extra_y = 0.0;

	if (kind > 19.5)
	{
		// === SILKY-SMOOTH IRIDESCENT LIQUID SOAP / WATER BUBBLE (kind 20.0) ===
		float rad_xz = scale_xz;
		float rad_y = scale_y;
		float pitch = bob_amp;
		float phase = bob_phase;
		float squash = i_data2.y;
		// Organic liquid surface-tension wobble (pulses gently in flight and stronger on bounce/launch!)
		float wob_amp = 0.024 + 0.038 * saturate(squash);
		float w1 = sin(lp.x * 3.8 + TIME_NOW * 5.2 + phase) * cos(lp.y * 3.4 - TIME_NOW * 4.3 + phase * 0.7);
		float w2 = sin(lp.z * 4.4 - TIME_NOW * 4.7 + phase * 1.3) * cos(lp.x * 2.9 + lp.y * 3.1 + TIME_NOW * 3.6);
		float disp = (w1 * 0.60 + w2 * 0.40) * wob_amp;
		vec3 p_wob = lp * (1.0 + disp);
		vec3 n_wob = normalize(ln + vec3(
			cos(lp.x * 3.8 + TIME_NOW * 5.2 + phase),
			sin(lp.y * 3.4 - TIME_NOW * 4.3 + phase * 0.7),
			cos(lp.z * 4.4 - TIME_NOW * 4.7 + phase * 1.3)
		) * (wob_amp * 1.65));
		// Apply squash-and-stretch with inverse-transpose normal correction so Fresnel never distorts
		vec3 sc_p = vec3(p_wob.x * rad_xz, p_wob.y * rad_y, p_wob.z * rad_xz);
		vec3 sc_n = normalize(vec3(n_wob.x / max(rad_xz, 1.0), n_wob.y / max(rad_y, 1.0), n_wob.z / max(rad_xz, 1.0)));
		float cp = cos(pitch);
		float sp = sin(pitch);
		vec3 pp = vec3(sc_p.x, sc_p.y * cp - sc_p.z * sp, sc_p.y * sp + sc_p.z * cp);
		vec3 pn = vec3(sc_n.x, sc_n.y * cp - sc_n.z * sp, sc_n.y * sp + sc_n.z * cp);
		vec3 rw = vec3(pp.x * cy + pp.z * sy, pp.y, -pp.x * sy + pp.z * cy);
		rot_n = normalize(vec3(pn.x * cy + pn.z * sy, pn.y, -pn.x * sy + pn.z * cy) + vec3(0.0, 1e-5, 0.0));
		world = pos + rw;
		clip_pos = to_clip(world);
		out_leaf = vec4(i_data2.rgb, phase);
	}
	else if (kind > 18.5)
	{
		// === INTERACTIVE 3D UNDERWATER FISH (kind 19.0): authentic sinusoidal tail swimming S-wave! ===
		float scale = scale_xz;
		float pitch = scale_y;
		float bank = bob_amp;
		float swim_ph = bob_phase;
		// Smooth carangiform undulation: snout stays steady while rear torso & forked tail flex fluidly!
		float tail_flex = smoothstep(0.32, -1.12, lp.z);
		float swave = sin(swim_ph + lp.z * 3.6) * (0.28 * tail_flex * tail_flex + 0.032);
		lp.x += swave;
		float cp = cos(pitch);
		float sp = sin(pitch);
		vec3 pp = vec3(lp.x, lp.y * cp + lp.z * sp, -lp.y * sp + lp.z * cp);
		vec3 pn = vec3(ln.x, ln.y * cp + ln.z * sp, -ln.y * sp + ln.z * cp);
		float cb = cos(bank);
		float sb = sin(bank);
		vec3 bp = vec3(pp.x * cb - pp.y * sb, pp.x * sb + pp.y * cb, pp.z);
		vec3 bn = vec3(pn.x * cb - pn.y * sb, pn.x * sb + pn.y * cb, pn.z);
		vec3 sw = bp * scale;
		vec3 rw = vec3(sw.x * cy + sw.z * sy, sw.y, -sw.x * sy + sw.z * cy);
		rot_n = normalize(vec3(bn.x * cy + bn.z * sy, bn.y, -bn.x * sy + bn.z * cy) + vec3(0.0, 1e-5, 0.0));
		world = pos + rw;
		clip_pos = to_clip(world);
	}
	else if (kind > 16.5)
	{
		// === WILDLIFE WING-WASH DUST PUFFS (kind 17.0) & FLUTTERING FEATHERS (kind 18.0) ===
		float scale = scale_xz;
		float pitch = scale_y;
		float bank = bob_amp;
		float cp = cos(pitch);
		float sp = sin(pitch);
		vec3 pp = vec3(lp.x, lp.y * cp + lp.z * sp, -lp.y * sp + lp.z * cp);
		vec3 pn = vec3(ln.x, ln.y * cp + ln.z * sp, -ln.y * sp + ln.z * cp);
		float cb = cos(bank);
		float sb = sin(bank);
		vec3 bp = vec3(pp.x * cb - pp.y * sb, pp.x * sb + pp.y * cb, pp.z);
		vec3 bn = vec3(pn.x * cb - pn.y * sb, pn.x * sb + pn.y * cb, pn.z);
		vec3 sw = bp * scale;
		vec3 rw = vec3(sw.x * cy + sw.z * sy, sw.y, -sw.x * sy + sw.z * cy);
		rot_n = normalize(vec3(bn.x * cy + bn.z * sy, bn.y, -bn.x * sy + bn.z * cy) + vec3(0.0, 1e-5, 0.0));
		world = pos + rw;
		clip_pos = to_clip(world);
	}
	else if (kind > 11.5)
	{
		// === LIVING 3D WILDLIFE: ODYSSEY BIRDS (kind 12.x), NOCTURNAL BATS (kind 13.0) ===
		// === REAL DYNAMIC SHADOW PASS (kind 14.0/15.0) & FAR HORIZON BIRD FLOCKS (kind 16.0) ===
		// Rendered at silky 60 FPS with rigid shoulder-pivot wings & real 3D pitch!
		bool is_horizon_bird = (kind > 15.5);
		bool is_flock_bird = is_horizon_bird || (kind > 12.45 && kind < 12.55);
		bool is_shadow = (!is_horizon_bird && kind > 13.5);
		bool is_bat = is_shadow ? (kind > 14.5) : (!is_horizon_bird && kind > 12.55);
		float scale = scale_xz;
		float pitch = scale_y;       // i_data1.x: true 3D body pitch angle in radians (+up climb/flare, -down peck/dive!)
		float bank = bob_amp;        // i_data1.z: aerodynamic roll angle into turns (rad)
		float wing_ang = bob_phase;  // i_data1.w: smooth 60 FPS wing flap angle (rad)
		float fold = saturate(i_data3.w); // 0.0 = wide open wings, 1.0 = neatly folded against plump sides!

		if (is_flock_bird)
		{
			// === SLEEK SWEPT-WING MIGRATORY FLOCK BIRD (overhead & horizon V-formations!) ===
			// Always keeps crisp swept-back crescent wings pointing unmistakably FORWARD along velocity!
			if (part > 2.5 && part < 3.5)
			{
				float side = (lp.x >= 0.0) ? 1.0 : -1.0;
				vec3 piv = vec3(side * 0.16, 0.08, 0.04);
				vec3 w = lp - piv;
				float span = saturate(abs(w.x) / 2.00);
				// Graceful gull-wing articulation: smooth flexible tip bend, zero forward sweep
				float flap_a = wing_ang * (0.70 + 0.44 * span) * side;
				float cz = cos(flap_a);
				float sz = sin(flap_a);
				vec3 wr = vec3(w.x * cz - w.y * sz, w.x * sz + w.y * cz, w.z);
				vec3 nr = vec3(ln.x * cz - ln.y * sz, ln.x * sz + ln.y * cz, ln.z);
				lp = piv + wr;
				ln = normalize(nr + vec3(0.0, 1e-5, 0.0));
			}
			else
			{
				lp.y -= sin(wing_ang) * 0.035;
			}
		}
		else if (!is_bat)
		{
			if (part > 3.5 && part < 4.5)
			{
				// Little orange feet (part == 4): planted on ground/perch when folded/standing, tucked under belly in flight!
				float tuck = 1.0 - smoothstep(0.25, 0.80, fold);
				lp = mix(lp, vec3(lp.x * 0.65, 0.14, -0.22), tuck);
			}
			else if (part > 2.5 && part < 3.5)
			{
				// === RIGID 3D SHOULDER-PIVOT WING ROTATION (compact backward tuck when folded — NEVER clips ground!) ===
				float side = (lp.x >= 0.0) ? 1.0 : -1.0;
				vec3 piv = vec3(side * 0.34, 0.42, 0.04);
				vec3 w = lp - piv;
				float span = saturate(abs(w.x) / 1.32);

				// Real birds bend their elbow & wrist when folding wings so the folded wing fits neatly along the flank!
				w.x *= mix(1.0, 0.48, fold);
				w.z *= mix(1.0, 0.72, fold);

				// 1. Open-flight flapping rotation around local +Z shoulder hinge (deep powerful strokes!)
				float flap_a = wing_ang * (0.90 + 0.28 * span);
				// 2. Folded-wing resting rotation: gentle -0.26 rad slant so wingtips stay high above the feet & floor!
				float z_rot = mix(flap_a, -0.26, fold) * side;
				float cz = cos(z_rot);
				float sz = sin(z_rot);
				vec3 wr = vec3(w.x * cz - w.y * sz, w.x * sz + w.y * cz, w.z);
				vec3 nr = vec3(ln.x * cz - ln.y * sz, ln.x * sz + ln.y * cz, ln.z);

				// Real bird rowing motion in flight + clean BACKWARD sweep along plump flanks toward tail when folded!
				float open_row = (1.0 - fold) * clamp(wing_ang * 0.22, -0.24, 0.24);
				float y_sweep = (fold * 1.24 + open_row) * side;
				float cs = cos(y_sweep);
				float ss = sin(y_sweep);
				vec3 ws = vec3(wr.x * cs + wr.z * ss, wr.y, -wr.x * ss + wr.z * cs);
				vec3 ns = vec3(nr.x * cs + nr.z * ss, nr.y, -nr.x * ss + nr.z * cs);

				// Pull shoulder pivot slightly inward & upward when tucked so folded wings hug the plump body seamlessly
				vec3 piv_cur = piv + vec3(-side * 0.03 * fold, 0.04 * fold, 0.02 * fold);
				lp = piv_cur + ws;
				ln = normalize(ns + vec3(0.0, 1e-5, 0.0));
			}
			else
			{
				// Body (0), curved beak (1), long tapered tail (2) & glossy 3D eyes (5):
				// Subtle aerodynamic lift recoil: smooth body rise on wing downstroke without visual bouncing
				float open_w = 1.0 - fold;
				lp.y -= sin(wing_ang) * 0.045 * open_w;
				// Subtle lively head glance when perched/alert (around head center z=0.42, y=0.60)
				if (fold > 0.35 && abs(pitch) < 0.35)
				{
					float head_w = max(smoothstep(0.28, 0.46, lp.z), (part > 4.5 ? 1.0 : 0.0)) * smoothstep(0.35, 0.85, fold);
					if (head_w > 0.01)
					{
						float glance = sin(TIME_NOW * 1.45 + pos.x * 0.013 + pos.z * 0.017) * 0.24 * head_w;
						float cg = cos(glance);
						float sg = sin(glance);
						float hz = lp.z - 0.36;
						float hx = lp.x;
						lp.x = hx * cg + hz * sg;
						lp.z = 0.36 - hx * sg + hz * cg;
					}
				}
			}
		}
		else
		{
			// Nocturnal 3D Bat: rigid shoulder-pivot flapping wings in flight, wrapped cloak when perched!
			if (part > 1.5)
			{
				float side = (lp.x >= 0.0) ? 1.0 : -1.0;
				vec3 piv = vec3(side * 0.14, 0.04, 0.04);
				vec3 w = lp - piv;
				float span = saturate(abs(w.x) / 1.48);
				float z_rot = mix(wing_ang * (0.90 + 0.22 * span), -1.28, fold) * side;
				float cz = cos(z_rot);
				float sz = sin(z_rot);
				vec3 wr = vec3(w.x * cz - w.y * sz, w.x * sz + w.y * cz, w.z);
				vec3 nr = vec3(ln.x * cz - ln.y * sz, ln.x * sz + ln.y * cz, ln.z);
				float y_sweep = fold * 0.65 * side;
				float cs = cos(y_sweep);
				float ss = sin(y_sweep);
				vec3 ws = vec3(wr.x * cs + wr.z * ss, wr.y, -wr.x * ss + wr.z * cs);
				vec3 ns = vec3(nr.x * cs + nr.z * ss, nr.y, -nr.x * ss + nr.z * cs);
				lp = piv + ws;
				ln = normalize(ns + vec3(0.0, 1e-5, 0.0));
			}
			else
			{
				lp.y -= sin(wing_ang) * 0.06 * (1.0 - fold);
			}
		}

		// Apply TRUE 3D BODY PITCH around local +X (pivot at chest/ankles y=0.22 so feet stay planted when pecking!)
		// +pitch tilts beak UP (climbing / landing flare); -pitch tilts beak DOWN (pecking / descending glide)!
		float pitch_mask = (!is_bat && part > 3.5 && part < 4.5 && fold > 0.35) ? 0.0 : 1.0;
		float eff_pitch = pitch * pitch_mask;
		float cp = cos(eff_pitch);
		float sp = sin(eff_pitch);
		float py = lp.y - 0.24;
		vec3 pp = vec3(lp.x, py * cp + lp.z * sp + 0.24, -py * sp + lp.z * cp);
		vec3 pn = vec3(ln.x, ln.y * cp + ln.z * sp, -ln.y * sp + ln.z * cp);
		if (!is_bat && part > 2.5 && part < 3.5 && fold > 0.35)
		{
			// Guarantee folded wings NEVER clip into the ground even during deep pecking or hopping!
			pp.y = max(pp.y, 0.14 * smoothstep(0.35, 0.70, fold));
		}

		// Apply aerodynamic banking roll around local forward axis (+Z), then scale & yaw into world space
		float cb = cos(bank);
		float sb = sin(bank);
		vec3 bp = vec3(pp.x * cb - pp.y * sb, pp.x * sb + pp.y * cb, pp.z);
		vec3 bn = vec3(pn.x * cb - pn.y * sb, pn.x * sb + pn.y * cb, pn.z);
		vec3 scaled_w = bp * scale;
		vec3 rot_pw = vec3(scaled_w.x * cy + scaled_w.z * sy, scaled_w.y, -scaled_w.x * sy + scaled_w.z * cy);
		rot_n = normalize(vec3(bn.x * cy + bn.z * sy, bn.y, -bn.x * sy + bn.z * cy) + vec3(0.0, 1e-5, 0.0));
		world = pos + rot_pw;
		if (is_shadow)
		{
			float floor_y = i_data2.x;
			float sh_op   = i_data2.y;
			vec2 on_map = (world.xz - max(world.y - floor_y, 0.0) * LEAN - MAP_CENTER.xz) / MAP_SIZE;
			float height = world.y - MAP_CENTER.y;
			clip_pos = vec4(on_map.x, SCREEN_UP * on_map.y, saturate(0.5 - height / 20000.0), 1.0);
			// +70u vertical floor guard: 100% full crisp shadow on platforms/bridges/pillars/slopes, ZERO bleed-through below!
			out_leaf = vec4(height, floor_y + 70.0 - MAP_CENTER.y, sh_op, 1.0);
		}
		else if (is_horizon_bird)
		{
			vec3 v = seen(world - CAMERA);
			float v_near = 250.0;
			float v_far = 115000.0;
			float z = v_far * (v.z - v_near) / (v_far - v_near);
			clip_pos = vec4(v.x / (TAN_HALF_FOV * ASPECT), v.y / TAN_HALF_FOV, HOMOGENEOUS > 0.5 ? 2.0 * z - v.z : z, v.z);
			extra_y = v.y / (max(v.z, 1.0) * TAN_HALF_FOV);
		}
		else
		{
			clip_pos = to_clip(world);
		}
	}
	else
	{
		// === WORLD BEYOND DISTANT 3D SCENERY ===
		if (kind > 0.5 && kind < 1.5 && part > 4.5 && part < 5.5)
		{
			float rise = max(lp.y - 1.38, 0.0);
			float phase = TIME_NOW * 1.15 + i_data3.w * 1.7 + rise * 4.5;
			lp.x += sin(phase) * 0.045 * rise + WIND * 0.06 * rise;
			lp.z += cos(phase * 0.83) * 0.035 * rise;
			lp.y += sin(TIME_NOW * 0.85 + i_data3.w) * 0.03 * rise;
		}
		else if (kind > 1.5 && kind < 2.5 && part > 1.5 && part < 2.5 && lp.y > 2.24)
		{
			lp.z += sin(TIME_NOW * 3.6 + lp.x * 14.0 + pos.x * 0.001) * 0.025 * max(lp.x, 0.0);
		}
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

		if (kind > 10.5 && kind < 11.5)
		{
			float r_sea = length(lp.xz);
			float swell_env = smoothstep(0.02, 0.14, r_sea) * (1.0 - smoothstep(0.55, 0.94, r_sea));
			float w_amp = (48.0 + 75.0 * WIND) * swell_env;
			float s1 = sin(world.x * 0.00055 + world.z * 0.00038 - TIME_NOW * 1.35);
			float s2 = cos(world.x * 0.00042 - world.z * 0.00062 - TIME_NOW * 1.05);
			world.y += (s1 * 0.62 + s2 * 0.38) * w_amp;
		}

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
	v_leaf = out_leaf;
	v_light = vec4(i_data3.rgb, extra_y);
}
