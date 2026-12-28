$input a_position, a_texcoord1, a_texcoord2, a_texcoord3, a_texcoord4
$output v_world, v_direction, v_facing, v_leaf, v_light

#include "trees.sh"

// The attributes are those of struct TreeVertex in trees.h, four at a time
void main()
{
	vec3 face = vec3(a_texcoord2.yzw);
	vec3 world = tree_position(a_position.xyz, vec3(a_position.w, a_texcoord1.xy), face, a_texcoord3.w, a_texcoord4.x, a_texcoord4.y, a_texcoord4.z);
	v_world = vec4(world, a_texcoord3.z);
	v_direction = vec4(turned(vec3(a_texcoord1.zw, a_texcoord2.x)), a_texcoord4.x);
	v_facing = vec4(turned(face), a_position.y);
	v_leaf = vec4(a_texcoord3.xy, a_texcoord4.y, a_texcoord4.w);
	v_light = vec4_splat(0.0);
	gl_Position = to_clip(world);
}
