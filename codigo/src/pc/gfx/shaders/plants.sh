// What grass and flowers share: the same as grass_source in gfx_metal.m
#include <bgfx_shader.sh>
#include "scene.sh"
#include "noise.sh"
#include "puddles.sh"

uniform vec4 u_grass[5];  // Color of the ground, 1 if it is a photo; fog, distance between tufts; origin: x and z, cosine and sine of its turn;
                          // where there are fewer, where they end, how far flowers are open and hang; 1 for a meadow, number of tracks, mud, 1 if its places are chosen
uniform vec4 u_pounds[4]; // Where the player fell on it: the place and how flat it still is
uniform vec4 u_tracks[20]; // And where he slid: the place and half the width, then the other end and how flat

#define GROUND  u_grass[0].rgb
#define PHOTO   u_grass[0].w
#define FOG     u_grass[1].rgb
#define SPACING u_grass[1].w
#define ORIGIN  u_grass[2]
#define FULL    u_grass[3].x
#define RANGE   u_grass[3].y
#define OPEN    u_grass[3].z
#define DROOP   u_grass[3].w
#define MEADOW  u_grass[4].x
#define MUD     u_grass[4].z
#define CHOSEN  u_grass[4].w
#define TRACKS  int(u_grass[4].y + 0.5)

#define WIND_DIRECTION vec2(0.943858, 0.330350)

struct Tuft
{
	vec3 position;
	float rank;
	float random;
	vec4 shade; // The light of the level, and how much fog there is
	vec2 lean;  // Of the ground
	vec2 push;
};

// What draw_grass in gfx_bgfx_plants.h packed
Tuft unpacked(vec4 data0, vec4 data1)
{
	Tuft t;
	t.position = data0.xyz;
	t.rank = data0.w / 65535.0;
	t.random = data1.x / 65536.0;
	float a = floor(data1.y / 65536.0);
	float b = floor((data1.y - a * 65536.0) / 256.0);
	t.shade.rgb = vec3(a, b, data1.y - a * 65536.0 - b * 256.0) / 255.0;
	a = floor(data1.z / 65536.0);
	b = floor((data1.z - a * 65536.0) / 256.0);
	t.shade.a = a / 255.0;
	t.lean = (vec2(b, data1.z - a * 65536.0 - b * 256.0) - vec2_splat(128.0)) / 127.0;
	a = floor(data1.w / 256.0);
	t.push = (vec2(a, data1.w - a * 256.0) - vec2_splat(128.0)) / 127.0;
	return t;
}

float number(float seed)
{
	return fract(sin(seed * 12.9898) * 43758.5453);
}

// What each blade looks like must turn with the object it grows on
vec2 turned(vec2 v)
{
	return vec2(ORIGIN.z * v.x + ORIGIN.w * v.y, ORIGIN.z * v.y - ORIGIN.w * v.x);
}
vec3 before_turn(vec3 p)
{
	vec2 v = p.xz - ORIGIN.xy;
	v = vec2(ORIGIN.z * v.x - ORIGIN.w * v.y, ORIGIN.w * v.x + ORIGIN.z * v.y) + ORIGIN.xy;
	return vec3(v.x, p.y, v.y);
}

// On a slope the wind doesn't push blades into the ground
vec3 along_ground(vec2 v, vec3 up)
{
	vec3 level_one = vec3(v.x, 0.0, v.y);
	return level_one - up * dot(level_one, up);
}

// Pressed flat and outwards where he fell. The last one is how much.
vec3 pounded(vec3 p)
{
	vec3 all_of_it = vec3_splat(0.0);
	for (int i = 0; i < 4; i++)
	{
		vec3 d = p - u_pounds[i].xyz;
		float away = length(d.xz);
		float k = u_pounds[i].w * falls(44.0, 74.0, away) * falls(30.0, 60.0, abs(d.y));
		if (k > all_of_it.z)
		{
			all_of_it = vec3(d.xz / max(away, 1.0) * k, k);
		}
	}
	int count = TRACKS;
	for (int j = 0; j < count; j++)
	{
		// Flat in the direction that he slid
		vec4 from = u_tracks[2 * j];
		vec4 to = u_tracks[2 * j + 1];
		vec3 way = to.xyz - from.xyz;
		vec3 d = p - from.xyz;
		d -= way * saturate(dot(d, way) / max(dot(way, way), 1.0));
		float k = to.w * falls(from.w - 10.0, from.w, length(d.xz)) * falls(30.0, 60.0, abs(d.y));
		if (k > all_of_it.z)
		{
			all_of_it = vec3(way.xz / max(length(way), 1.0) * k, k);
		}
	}
	return all_of_it;
}

// How many are left at a distance. The same as density() in grass.c
float kept_at(float away)
{
	return (away <= FULL ? 1.0 : pow(FULL / away, 1.4)) * saturate((RANGE - away) / (0.3 * RANGE));
}

// Nothing grows in mud
float outside_mud(vec3 place, vec3 up)
{
	float left = 1.0;
	BRANCH
	if (MUD > 0.0)
	{
		left -= 0.97 * mud_at(hollows(place.xz, CHOSEN), up.y, MUD, 0.0);
	}
	return left;
}

float gust_at(vec2 p)
{
	return noise3(vec3(p / 420.0 - WIND_DIRECTION * (0.5 * TIME_NOW + 1.1 * BLOWN), TIME_NOW * 0.12));
}
