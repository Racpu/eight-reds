$input v_tex, v_fog, v_input1, v_input2, v_input3, v_input4

#include "game.sh"

// For what lies on another surface. Like glPolygonOffset(-2, -2), which bgfx does not have.
void main()
{
	float z = gl_FragCoord.z;
	float slope = max(abs(dFdx(z)), abs(dFdy(z)));
	gl_FragColor = game_color(v_tex, v_fog, v_input1, v_input2, v_input3, v_input4, gl_FragCoord.xy);
	gl_FragDepth = clamp(z - 2.0 * slope - 2.0 / 8388608.0, 0.0, 1.0);
}
