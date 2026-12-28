$input v_tex

#include <bgfx_shader.sh>

SAMPLER2D(s_tex0, 0); // The scene without the object

uniform vec4 u_fade; // How much of the object is seen

void main()
{
	gl_FragColor = vec4(texelFetch(s_tex0, ivec2(gl_FragCoord.xy), 0).rgb, 1.0 - u_fade.x);
}
