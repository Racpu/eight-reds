$input v_tex

#include "sky.sh"

// By day, as in the original
void main()
{
	gl_FragColor = usual_sky(v_tex * 2.0 - vec2_splat(1.0), TOP, HORIZON, CLOUD);
}
