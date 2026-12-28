$input v_tex, v_fog, v_input1, v_input2, v_input3, v_input4

#include "game.sh"

void main()
{
	gl_FragColor = game_color(v_tex, v_fog, v_input1, v_input2, v_input3, v_input4, gl_FragCoord.xy);
}
