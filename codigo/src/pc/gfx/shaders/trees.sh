// Trees with a trunk, branches and leaves: the same as tree_source in gfx_metal.m
#include <bgfx_shader.sh>
#include "scene.sh"
#include "noise.sh"

uniform vec4 u_tree[3]; // Position, scale; turn, snow, dust, how many leaves; opacity of the shadow, kind, 1 with a photo of bark,
                        // radius around the line to the player without leaves

#define ROOT    u_tree[0].xyz
#define SCALE   u_tree[0].w
#define TURN    u_tree[1].x
#define SNOW    u_tree[1].y
#define DUST    u_tree[1].z
#define DETAIL  u_tree[1].w
#define OPACITY u_tree[2].x
#define KIND    u_tree[2].y
#define PHOTO   u_tree[2].z
#define CLEAR   u_tree[2].w

vec3 turned(vec3 v)
{
	float s = sin(TURN);
	float c = cos(TURN);
	return vec3(v.x * c + v.z * s, v.y, v.z * c - v.x * s);
}

// Where the wind and the weather have moved a vertex to
vec3 tree_position(vec3 position, vec3 middle, vec3 face, float flex, float phase, float part, float rank)
{
	vec3 center = turned(middle);
	vec3 p = turned(position);
	if ((part > 0.5 && part < 2.5) || part > 4.5)
	{
		// Far away there are fewer but larger leaves
		float size = part > 4.5 ? 1.0 : saturate((DETAIL - rank) / 0.12) * min(1.0 / sqrt(DETAIL), 1.7);
		if (CLEAR > 0.0)
		{
			// Those that would hide the player make way, bit by bit, or they would blink when the camera turns
			vec3 line_to = PLAYER - CAMERA;
			vec3 from = ROOT + center * SCALE - CAMERA;
			float along = dot(from, line_to) / max(dot(line_to, line_to), 1.0);
			float away = length(from - line_to * clamp(along, 0.0, 1.0));
			size *= smoothstep(0.55, 2.0, away / CLEAR + 1.5 * smoothstep(1.0, 1.0 + 60.0 / max(length(line_to), 1.0), along));
		}
		p = center + (p - center) * size;
	}
	vec3 wind = vec3(0.943858, 0.0, 0.330350);
	float turn = phase * 6.2832;
	float gust = smoothstep(0.2, 0.85, noise3(vec3((ROOT.xz + center.xz) / 520.0 - wind.xz * (0.35 * TIME_NOW + 0.9 * BLOWN), TIME_NOW * 0.11)));
	float ripple = noise3((ROOT + center) / 105.0 - wind * (0.7 * TIME_NOW + 1.7 * BLOWN));
	float h = max(p.y, 0.0) / 500.0;
	// The trunk hardly moves, as the player climbs it
	vec3 moved = wind * h * h * WIND * (5.0 * gust + 1.5 * sin(TIME_NOW * 1.3 + ROOT.x));
	if (KIND > 3.5)
	{
		// Palm leaves are blown to one side and beat
		float push = WIND * (0.35 + 0.65 * gust);
		moved += flex * (wind * 88.0 * push + vec3(0.0, -34.0 * push + (3.0 + 13.0 * WIND) * sin(1.6 * TIME_NOW + 4.5 * BLOWN + turn), 0.0));
		moved.y -= flex * 16.0 * RAIN;
	}
	else
	{
		float broad = KIND < 1.5 ? 1.0 : 0.0;
		float stiff = mix(0.62, 1.0, broad);
		moved += flex * stiff * wind * WIND * (24.0 * gust + 15.0 * (ripple - 0.4));
		moved.y += flex * stiff * ((1.0 + 7.0 * WIND) * sin(1.1 * TIME_NOW + 2.0 * BLOWN + turn + center.x * 0.02) - 7.0 * RAIN - 7.0 * SNOW * broad);
	}
	if (part > 0.5 && part < 1.5)
	{
		// Every twig trembles
		float shake = sin(2.2 * TIME_NOW + 8.0 * BLOWN + turn * 3.0) * (0.05 + 0.30 * WIND * ripple);
		moved += face * shake * dot(p - center, vec3(0.472866, 0.788110, 0.394055));
	}
	return ROOT + (p + moved) * SCALE;
}
