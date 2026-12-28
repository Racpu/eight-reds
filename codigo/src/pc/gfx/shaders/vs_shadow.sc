$input a_position, a_texcoord0
$output v_map_tex, v_map

#include <bgfx_shader.sh>
#include "scene.sh"

uniform vec4 u_caster; // Height of the ground, of its lowest part, opacity

// The shadow map shows the casters from above, each leaning away from the sun from its lowest part on. That keeps shadows of
// what is in the air right below it, which helps to jump. Red: height of the top, green: of the ground, blue: opacity.
void main()
{
	vec3 p = from_view(vec3(a_position.x * ASPECT * TAN_HALF_FOV, a_position.y * TAN_HALF_FOV, a_position.w));
	vec2 on_map = (p.xz - max(p.y - u_caster.y, 0.0) * LEAN - MAP_CENTER.xz) / MAP_SIZE;
	float height = p.y - MAP_CENTER.y;
	gl_Position = vec4(on_map.x, SCREEN_UP * on_map.y, saturate(0.5 - height / 20000.0), 1.0);
	v_map_tex = vec4(a_texcoord0, 0.0, 0.0);
	v_map = vec4(height, u_caster.x - MAP_CENTER.y, u_caster.z, 1.0);
}
