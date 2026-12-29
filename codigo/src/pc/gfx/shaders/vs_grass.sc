$input a_position, i_data0, i_data1
$output v_plain

#include "plants.sh"

SAMPLER2D(s_tex0, 0); // The photo of the ground

// The vertices have the number of the blade in the tuft, how far along it they are, and the side
void main()
{
	Tuft t = unpacked(i_data0, i_data1);
	float along = a_position.y;
	float seed = t.random * 7.0 + a_position.x * 1.37 + 0.31;
	float r0 = number(seed);
	float r1 = number(seed + 3.1);
	float r2 = number(seed + 5.7);
	float r3 = number(seed + 8.3);

	vec3 p = t.position;
	float away = length(p - CAMERA);
	float kept = kept_at(away);
	// Those that disappear next have already become short
	float grown = saturate((kept - t.rank) / (0.25 * kept + 0.0001));

	vec3 up = vec3(t.lean.x, sqrt(max(1.0 - dot(t.lean, t.lean), 0.0)), t.lean.y);
	vec3 pound = pounded(p);
	vec2 push = mix(t.push, pound.xy * 0.95, pound.z);
	// Live radial grass parting around Mario's boots and legs as he runs or lands
	vec3 mp = p - PLAYER;
	float mdist = length(mp.xz);
	float mvert = falls(24.0, 74.0, abs(mp.y - 12.0));
	float mpush = falls(14.0, 58.0, mdist) * mvert;
	if (mpush > 0.001)
	{
		vec2 mdir = mp.xz / max(mdist, 1.0);
		push = mix(push, mdir * 0.95, mpush * 0.88);
	}
	vec3 place = before_turn(p);
	grown *= outside_mud(place, up);
	float patches = noise3(place / 260.0 + vec3_splat(3.0));
	float plume = smoothstep(0.58, 0.90, patches);
	bool broadleaf = (a_position.x < 0.5 && r0 > 0.88);
	float height = (broadleaf ? 5.5 + 4.5 * r2 : (9.0 + 9.0 * r0) * (1.0 + 0.38 * plume)) * (0.7 + 0.6 * patches) * grown * (1.0 - 0.45 * pound.z);

	float angle = r1 * 6.2832;
	vec2 facing = turned(vec2(cos(angle), sin(angle)));
	vec2 aside = turned((vec2(r2, r3) - vec2_splat(0.5)) * SPACING * 1.3);
	p.xz += aside;
	p.y -= dot(aside, t.lean) / max(up.y, 0.3);

	// Gusts travel over the lawn, and each blade trembles a little
	float gust = gust_at(p.xz);
	float tremble = sin(3.0 * TIME_NOW + 5.0 * BLOWN + r2 * 6.2832 + dot(p.xz, WIND_DIRECTION) * 0.03);
	vec2 bend = facing * (0.18 + 0.35 * r3);
	bend += WIND_DIRECTION * WIND * (1.7 * smoothstep(0.25, 0.8, gust) + 0.18 * tremble);
	bend *= 1.0 - 0.7 * saturate(length(push));
	bend += push * 2.6;
	float bent = length(bend);
	// Bent blades keep their length
	vec3 tip = (up + along_ground(bend, up) * along) / sqrt(1.0 + bent * bent * along);
	tip *= 1.0 - 0.45 * saturate(length(push));
	vec3 at = p + tip * height * along;

	vec3 to_camera = normalize(CAMERA - p);
	float width = (broadleaf ? 1.85 + 0.75 * r2 : 0.75 + 0.55 * r2) / sqrt(max(kept, 0.02)) * (SPACING / 9.0);
	width = max(width, 0.55 * PIXEL * away) * (broadleaf ? (0.45 + 0.85 * sin(along * 2.5)) : (1.0 - 0.45 * along)) * min(1.0, grown * 2.0);
	// Turned partly to the camera, so that no blade is seen from its edge
	vec3 across = normalize(cross(to_camera, up) + 0.6 * vec3(facing.x, 0.0, facing.y));
	at += across * a_position.z * width;
	gl_Position = to_clip(at);

	// The color of the ground, so that both look like one lawn from a distance
	vec3 color = GROUND;
	if (PHOTO > 0.0)
	{
		color *= texture2DLod(s_tex0, vec2_splat(0.5), PHOTO).rgb;
	}
	color *= 0.9 + 0.13 * noise3(place / 1100.0) + 0.07 * noise3(place / 310.0 + vec3_splat(7.0));
	float near_by = saturate(1.3 - away / RANGE * 1.5);
	color *= mix(1.0, mix(0.48, 1.28, along) * (0.86 + 0.28 * r3), near_by);
	// Hemisphere sky-bounce sheen on blade tips + warm soil AO near roots + sun translucency
	float back_light = saturate(dot(-to_camera, SUN));
	float through = back_light * back_light * along * (1.0 - RAIN);
	color *= mix(vec3(0.92, 0.96, 0.86), vec3(0.94, 1.02, 1.08), along * 0.45 * OPEN_SKY);
	color *= mix(vec3_splat(1.0), vec3(1.28, 1.05, 0.8), near_by * along * (0.7 * r1 * r1 + 0.5 * through));
	if (broadleaf)
	{
		color *= vec3(0.84, 1.06, 0.82);
	}
	color *= 1.0 + 0.25 * near_by * along * WIND * smoothstep(0.45, 0.85, gust);
	color *= 1.1 * (1.0 - 0.16 * RAIN);
	color = saturate(color * t.shade.rgb);
	v_plain = mix(color, FOG, t.shade.a);
}
