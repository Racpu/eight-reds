$input v_tex

#include "sky.sh"

SAMPLER2D(s_behind, 2); // The picture

// Among clouds: by day it is the picture, and then the same clouds in other colors
void main()
{
	vec2 at = v_tex * 2.0 - vec2_splat(1.0);
	vec3 behind = texelFetch(s_behind, ivec2(gl_FragCoord.xy), 0).rgb;
	vec4 changed = day_sky(at, behind);
	if (PICTURE < 1.0)
	{
		vec4 over = usual_sky(at, USUAL_TOP, USUAL_HORIZON, USUAL_CLOUD);
		changed.rgb = mix(over.rgb + behind * (1.0 - over.a), changed.rgb, PICTURE);
	}
	gl_FragColor = changed;
}
