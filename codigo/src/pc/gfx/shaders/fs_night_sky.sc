$input v_tex

#include "sky.sh"

// At night only the light of the picture changes, so the black trees in it stay in front
void main()
{
	SkyLook l = look_at_sky(v_tex * 2.0 - vec2_splat(1.0));
	float n = puffs(l.q, l.footprint, SKY_TIME, 6);
	float heavy = puffs(l.q * 0.55 + vec2_splat(31.0), l.footprint * 0.55, SKY_TIME, 4);
	float cover = smoothstep(mix(0.46, 0.22, STORM), mix(0.66, 0.50, STORM), n);
	float light = mix(1.0, mix(0.95, 0.22, smoothstep(0.32, 0.66, heavy)), cover * (0.55 + 0.45 * STORM));
	light += 0.35 * cover * (1.0 - cover) * 2.0;
	gl_FragColor = vec4(vec3_splat(max(light - 1.0, 0.0)), min(light, 1.0));
}
