$input v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

/*
 * v_texcoord0  atlas position in texels
 * v_texcoord1  x base depth, y palette row
 */
SAMPLER2D(s_atlas, 0);
SAMPLER2D(s_palette, 1);

void main()
{
	vec4 texel = texture2DLod(s_atlas, (floor(v_texcoord0) + 0.5) / 2048.0, 0.0);
	if (texel.b < 0.5) {
		discard;
	}

	float index = floor(texel.r * 255.0 + 0.5);
	float row = floor(v_texcoord1.y + 0.5);
	gl_FragColor = texture2DLod(s_palette, vec2((index + 0.5) / 256.0, (row + 0.5) / 512.0), 0.0);
	gl_FragDepth = (floor(v_texcoord1.x + 0.5) + floor(texel.g * 255.0 + 0.5)) / 65535.0;
}
