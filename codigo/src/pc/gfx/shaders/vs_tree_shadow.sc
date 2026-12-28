$input a_position, a_texcoord1, a_texcoord2, a_texcoord3, a_texcoord4
$output v_map_tex, v_map

#include "trees.sh"

// Seen from above, like vs_shadow.sc does it for characters
void main()
{
	vec3 p = tree_position(a_position.xyz, vec3(a_position.w, a_texcoord1.xy), a_texcoord2.yzw, a_texcoord3.w, a_texcoord4.x, a_texcoord4.y, a_texcoord4.z);
	vec2 on_map = (p.xz - max(p.y - ROOT.y, 0.0) * LEAN - MAP_CENTER.xz) / MAP_SIZE;
	float height = p.y - MAP_CENTER.y;
	gl_Position = vec4(on_map.x, SCREEN_UP * on_map.y, saturate(0.5 - height / 20000.0), 1.0);
	v_map_tex = vec4(a_texcoord3.xy, a_texcoord4.y, 0.0);
	v_map = vec4(height, ROOT.y - MAP_CENTER.y, -OPACITY, 1.0); // Negative: not one of the casters
}
