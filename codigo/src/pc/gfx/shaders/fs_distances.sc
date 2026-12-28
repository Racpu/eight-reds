$input v_tex

#include "occlusion.sh"

SAMPLER2D(s_tex0, 0); // The depth

// The distance of one in four pixels. The search in fs_occlusion.sc looks at many places far apart, which is slow in the large depth.
void main()
{
	gl_FragColor = vec4(distance_of(texelFetch(s_tex0, ivec2(gl_FragCoord.xy) * 2, 0).r), 0.0, 0.0, 1.0);
}
