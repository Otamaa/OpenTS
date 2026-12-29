$input v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

SAMPLER2D(s_atlas, 0);	// R: color index, G: tile depth, B: covered.
SAMPLER2D(s_lut, 1);	// The drawers' 16 bit color tables, 256 per row.
SAMPLER2D(s_light, 2);	// Alpha value to shading band, one row per brightness.
SAMPLER2D(s_alpha, 3);	// The alpha buffer.

uniform vec4 u_terrainSize;		// Target width and height, atlas width and height.
uniform vec4 u_terrainRows;		// Color table rows, light rows.

float wsByte(float v)
{
	return floor(v * 255.0 + 0.5);
}

void main()
{
	vec4 texel = texture2DLod(s_atlas, (floor(v_texcoord0.xy) + 0.5) / u_terrainSize.zw, 0.0);
	if (texel.b < 0.5) {
		discard;
	}

	vec4 params = floor(v_texcoord1 + 0.5);		// Color row, light row, base depth.
	float alpha = wsByte(texture2DLod(s_alpha, (floor(v_texcoord0.zw) + 0.5) / u_terrainSize.xy, 0.0).r);
	float band = wsByte(texture2DLod(s_light, vec2((alpha + 0.5) / 256.0, (params.y + 0.5) / u_terrainRows.y), 0.0).r);
	vec2 color = texture2DLod(s_lut, vec2((wsByte(texel.r) + 0.5) / 256.0, (params.x + band + 0.5) / u_terrainRows.x), 0.0).rg;

	// The software sum is truncated to 16 bits.
	float z = mod(params.z + wsByte(texel.g), 65536.0);

	gl_FragColor = vec4(color, mod(z, 256.0) / 255.0, floor(z / 256.0) / 255.0);
	gl_FragDepth = z / 65535.0;
}
