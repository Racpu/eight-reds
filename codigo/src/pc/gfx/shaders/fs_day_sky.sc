$input v_tex

#include "sky.sh"

// Above the sea, by any time of day
void main()
{
	gl_FragColor = day_sky(v_tex * 2.0 - vec2_splat(1.0), vec3_splat(0.0));
}
