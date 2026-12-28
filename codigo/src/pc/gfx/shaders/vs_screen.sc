$input a_position
$output v_tex

#include <bgfx_shader.sh>

// One triangle that covers everything
void main()
{
	gl_Position = a_position;
	v_tex = a_position.xy * 0.5 + vec2_splat(0.5);
}
