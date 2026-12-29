$input a_position, a_texcoord0
$output v_map_tex, v_map

#include <bgfx_shader.sh>
#include "scene.sh"

uniform vec4 u_caster; // Caster mode (w < 0.5): ground, base, opacity. Sun shadow mode (w > 0.5): x = sun area

// Renders either character caster shadows (leaning from feet) or the full outdoor directional Sun Shadow Map
void main()
{
	vec3 p = from_view(vec3(a_position.x * ASPECT * TAN_HALF_FOV, a_position.y * TAN_HALF_FOV, a_position.w));
	v_map_tex = vec4(a_texcoord0, 0.0, 0.0);
	if (u_caster.w > 0.5)
	{
		vec3 s_dir = normalize(SUN);
		vec3 s_right = normalize(cross(vec3(0.0, 1.0, 0.0), s_dir));
		vec3 s_up = cross(s_dir, s_right);
		float area = u_caster.x;
		float texel = (2.0 * area) / 2048.0;
		vec2 origin_su = floor(vec2(dot(MAP_CENTER, s_right), dot(MAP_CENTER, s_up)) / texel) * texel;
		float origin_z = dot(MAP_CENTER, s_dir);
		vec2 on_sun = (vec2(dot(p, s_right), dot(p, s_up)) - origin_su) / area;
		float lz = dot(p, s_dir) - origin_z;
		gl_Position = vec4(on_sun.x, SCREEN_UP * on_sun.y, saturate(0.5 - lz / 24000.0), 1.0);
		v_map = vec4(lz + 16000.0, 0.0, 0.0, 1.0);
	}
	else
	{
		vec2 on_map = (p.xz - max(p.y - u_caster.y, 0.0) * LEAN - MAP_CENTER.xz) / MAP_SIZE;
		float height = p.y - MAP_CENTER.y;
		gl_Position = vec4(on_map.x, SCREEN_UP * on_map.y, saturate(0.5 - height / 20000.0), 1.0);
		v_map = vec4(height, u_caster.x - MAP_CENTER.y, u_caster.z, 1.0);
	}
}
