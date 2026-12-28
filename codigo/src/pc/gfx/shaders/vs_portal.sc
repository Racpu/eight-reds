$input a_position
$output v_world

#include <bgfx_shader.sh>
#include "scene.sh"

void main()
{
	v_world = vec4(a_position.xyz, 1.0);
	gl_Position = to_clip(a_position.xyz);
}
