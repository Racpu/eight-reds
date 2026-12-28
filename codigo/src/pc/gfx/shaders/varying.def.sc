vec2 v_tex    : TEXCOORD0 = vec2(0.0, 0.0);
vec4 v_fog    : TEXCOORD1 = vec4(0.0, 0.0, 0.0, 0.0);
vec4 v_input1 : TEXCOORD2 = vec4(0.0, 0.0, 0.0, 0.0);
vec4 v_input2 : TEXCOORD3 = vec4(0.0, 0.0, 0.0, 0.0);
vec4 v_input3 : TEXCOORD4 = vec4(0.0, 0.0, 0.0, 0.0);
vec4 v_input4 : TEXCOORD5 = vec4(0.0, 0.0, 0.0, 0.0);

vec4 a_position  : POSITION;
vec2 a_texcoord0 : TEXCOORD0;
vec4 a_texcoord1 : TEXCOORD1;
vec4 a_texcoord2 : TEXCOORD2;
vec4 a_texcoord3 : TEXCOORD3;
vec4 a_texcoord4 : TEXCOORD4;
vec4 a_texcoord5 : TEXCOORD5;

// Only for surfaces with relief. The names of these say nothing about what they are, see vs_material.sc
vec4 a_texcoord6 : TEXCOORD6;
vec4 a_texcoord7 : TEXCOORD7;
vec4 a_normal    : NORMAL;
vec4 a_tangent   : TANGENT;
vec4 a_bitangent : BITANGENT;
vec4 a_color0    : COLOR0;
vec4 a_color1    : COLOR1;
vec4 a_color2    : COLOR2;
vec4 a_color3    : COLOR3;
vec4 a_weight    : BLENDWEIGHT;

vec4 v_surface   : TEXCOORD6 = vec4(0.0, 0.0, 0.0, 0.0);
vec4 v_smooth    : TEXCOORD7 = vec4(0.0, 0.0, 0.0, 0.0);
vec4 v_edges     : TEXCOORD8 = vec4(0.0, 0.0, 0.0, 0.0);
flat vec4 v_flat0 : TEXCOORD9 = vec4(0.0, 0.0, 0.0, 0.0);
flat vec4 v_flat1 : TEXCOORD10 = vec4(0.0, 0.0, 0.0, 0.0);
flat vec4 v_flat2 : TEXCOORD11 = vec4(0.0, 0.0, 0.0, 0.0);
flat vec4 v_flat3 : TEXCOORD12 = vec4(0.0, 0.0, 0.0, 0.0);
flat vec4 v_flat4 : TEXCOORD13 = vec4(0.0, 0.0, 0.0, 0.0);
flat vec4 v_flat5 : TEXCOORD14 = vec4(0.0, 0.0, 0.0, 0.0);
flat vec4 v_flat6 : TEXCOORD15 = vec4(0.0, 0.0, 0.0, 0.0);

// For each copy of what is drawn many times. bgfx wants them at these places.
vec4 i_data0 : TEXCOORD31;
vec4 i_data1 : TEXCOORD30;
vec4 i_data2 : TEXCOORD29;
vec4 i_data3 : TEXCOORD28;

// Water
vec3 v_place  : TEXCOORD6 = vec3(0.0, 0.0, 0.0);
flat vec3 v_side   : TEXCOORD7 = vec3(0.0, 0.0, 0.0);
flat vec3 v_camera : TEXCOORD8 = vec3(0.0, 0.0, 0.0);

// Shadow map
vec4 v_map_tex : TEXCOORD0 = vec4(0.0, 0.0, 0.0, 0.0);
vec4 v_map     : TEXCOORD1 = vec4(0.0, 0.0, 0.0, 0.0);

// Grass, trees and railings
vec3 v_plain       : TEXCOORD0 = vec3(0.0, 0.0, 0.0);
vec4 v_world       : TEXCOORD0 = vec4(0.0, 0.0, 0.0, 0.0);
vec4 v_direction   : TEXCOORD1 = vec4(0.0, 0.0, 0.0, 0.0);
vec4 v_facing      : TEXCOORD2 = vec4(0.0, 0.0, 0.0, 0.0);
vec4 v_leaf        : TEXCOORD3 = vec4(0.0, 0.0, 0.0, 0.0);
vec4 v_light       : TEXCOORD4 = vec4(0.0, 0.0, 0.0, 0.0);

// Lamps
vec3 v_at           : TEXCOORD0 = vec3(0.0, 0.0, 0.0);
flat vec4 v_lamp0   : TEXCOORD1 = vec4(0.0, 0.0, 0.0, 0.0);
flat vec4 v_lamp1   : TEXCOORD2 = vec4(0.0, 0.0, 0.0, 0.0);
flat vec4 v_lamp2   : TEXCOORD3 = vec4(0.0, 0.0, 0.0, 0.0);

// Particles
vec4 v_part       : TEXCOORD0 = vec4(0.0, 0.0, 0.0, 0.0);
vec4 v_part_color : TEXCOORD1 = vec4(0.0, 0.0, 0.0, 0.0);
flat vec4 v_shape : TEXCOORD2 = vec4(0.0, 0.0, 0.0, 0.0);
