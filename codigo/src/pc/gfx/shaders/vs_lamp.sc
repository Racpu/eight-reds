$input a_position, i_data0, i_data1, i_data2
$output v_at, v_lamp0, v_lamp1, v_lamp2

#include <bgfx_shader.sh>
#include "scene.sh"

// Kind: 0 = castle window/torch, 1 = firefly, 2 = colored dynamic point light, 3 = butterfly, 4 = seagull
void main()
{
	vec3 v = seen(i_data0.xyz - CAMERA);
	float r = i_data0.w;
	float kind = i_data2.z;
	bool volume = kind < 0.5 || (kind > 1.5 && kind < 2.5);
	vec2 view = vec2(TAN_HALF_FOV * ASPECT, TAN_HALF_FOV);
	if (volume && length(v) < r * 1.5)
	{
		gl_Position = vec4(a_position.xy, 0.0, 1.0); // The camera is inside its light sphere
	}
	else if (v.z < (volume ? r * 0.5 : 20.0))
	{
		gl_Position = vec4(2.0, 2.0, 0.0, 1.0); // Behind the camera
	}
	else
	{
		// A bit larger for volumetric lights, as spheres are seen from closer than their middle
		gl_Position = vec4((v.xy + a_position.xy * r * (volume ? 1.35 : 1.0)) / v.z / view, 0.0, 1.0);
	}
	v_at = vec3(a_position.xy, v.z);
	v_lamp0 = i_data0;
	v_lamp1 = i_data1;
	v_lamp2 = i_data2;
}
