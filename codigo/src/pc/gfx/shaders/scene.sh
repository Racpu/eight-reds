// What the shaders that draw the scene themselves know about it. Set by set_scene_uniforms in gfx_bgfx_scene.h

uniform vec4 u_scene[11];

#define NEAR_Z       u_scene[0].x
#define FAR_Z        u_scene[0].y
#define TAN_HALF_FOV u_scene[0].z
#define ASPECT       u_scene[0].w
#define AXIS_X       u_scene[1].xyz // Of the world, with z away from the camera
#define AXIS_Y       u_scene[2].xyz
#define AXIS_Z       u_scene[3].xyz
#define HOMOGENEOUS  u_scene[1].w   // 1 if depth begins at -1 before it is written
#define SCREEN_UP    u_scene[2].w   // 1 if the first row of a picture is the lowest one, -1 if it is the highest one
#define PIXEL        u_scene[3].w   // The size of one at a distance of 1
#define CAMERA       u_scene[4].xyz
#define TIME_NOW     u_scene[4].w
#define SUN          u_scene[5].xyz
#define RAIN         u_scene[5].w
#define LEAN         u_scene[6].xy  // Of shadows, for each unit of height
#define BLOWN        u_scene[6].z   // The sum of the wind over time
#define WIND         u_scene[6].w
#define MAP_CENTER   u_scene[7].xyz // Of the shadows
#define MAP_SIZE     u_scene[7].w   // Half of its side
#define PICTURE_SIZE u_scene[8].xy
#define SAMPLES      u_scene[8].z
#define OPEN_SKY     u_scene[8].w
#define DAY_LIGHT    u_scene[9].xyz
#define SHADE        u_scene[9].w
#define PLAYER       u_scene[10].xyz

// As seen by the camera
vec3 seen(vec3 v)
{
	return AXIS_X * v.x + AXIS_Y * v.y + AXIS_Z * v.z;
}

vec4 to_clip(vec3 world)
{
	vec3 v = seen(world - CAMERA);
	float z = FAR_Z * (v.z - NEAR_Z) / (FAR_Z - NEAR_Z);
	return vec4(v.x / (TAN_HALF_FOV * ASPECT), v.y / TAN_HALF_FOV, HOMOGENEOUS > 0.5 ? 2.0 * z - v.z : z, v.z);
}

vec3 from_view(vec3 at)
{
	return CAMERA + vec3(dot(at, AXIS_X), dot(at, AXIS_Y), dot(at, AXIS_Z));
}

// Where a direction or a place that the camera sees is on the picture, from 0 to 1, and back
vec2 on_screen(vec3 v)
{
	return vec2_splat(0.5) + vec2(0.5, 0.5 * SCREEN_UP) * v.xy / (max(v.z, 1.0) * TAN_HALF_FOV * vec2(ASPECT, 1.0));
}
vec3 through_screen(vec2 uv)
{
	return vec3((uv.x * 2.0 - 1.0) * ASPECT * TAN_HALF_FOV, (uv.y * 2.0 - 1.0) * SCREEN_UP * TAN_HALF_FOV, 1.0);
}

float distance_of(float depth)
{
	return NEAR_Z * FAR_Z / (FAR_Z - depth * (FAR_Z - NEAR_Z));
}

float squared(vec3 v)
{
	return dot(v, v);
}
// From 1 down to 0
float falls(float from, float to, float x)
{
	return 1.0 - smoothstep(from, to, x);
}
