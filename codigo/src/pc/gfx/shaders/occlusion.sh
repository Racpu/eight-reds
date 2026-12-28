// Where corners and what touches the ground get less light, in pictures of half the size. The same as in effects_source of gfx_metal.m
#include <bgfx_shader.sh>
#include "scene.sh"

#define HALF_SIZE max(floor(PICTURE_SIZE * 0.5), vec2_splat(1.0))

// How much another place counts, from its distance to the camera
float similar(float there, float z)
{
	return saturate(1.0 - abs(there - z) / (z * 0.04 + 10.0));
}
