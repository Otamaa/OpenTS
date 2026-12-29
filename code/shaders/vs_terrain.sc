$input a_position, a_texcoord0, a_texcoord1
$output v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

void main()
{
	gl_Position = mul(u_viewProj, vec4(a_position.xy, 0.0, 1.0));
	v_texcoord0 = vec4(a_texcoord0, a_position);		// Atlas pixel, target pixel.
	v_texcoord1 = a_texcoord1;
}
