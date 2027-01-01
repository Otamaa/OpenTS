$input v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

SAMPLER2D(s_atlas, 0);	// R: color index, B: covered, G and A: depth offset, low and high.
SAMPLER2D(s_lut, 1);	// The drawers' 16 bit color tables, 256 per row.
SAMPLER2D(s_light, 2);	// Alpha value to shading band, one row per brightness.
SAMPLER2D(s_alpha, 3);	// The alpha buffer.
SAMPLER2D(s_under, 4);	// The color before the pass.

uniform vec4 u_terrainSize;		// Target width and height, atlas width and height.
uniform vec4 u_terrainRows;		// Color table rows, light rows, darken mask, flip under.

uniform vec4 u_terrainQuarter;	// Quarter mask.

float wsByte(float v)
{
	return floor(v * 255.0 + 0.5);
}

// A bitwise AND of two 16 bit values held in floats.
float wsAnd(float a, float b)
{
	float result = 0.0;
	float bit = 1.0;
	for (int i = 0; i < 16; ++i) {
		result += mod(a, 2.0) * mod(b, 2.0) * bit;
		a = floor(a / 2.0);
		b = floor(b / 2.0);
		bit *= 2.0;
	}
	return result;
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

	// Darkening and translucency mix with the color underneath. Each halves or quarters
	// and masks off the bits that bled across channels.
	if (params.w > 0.5) {
		vec2 at = (floor(v_texcoord0.zw) + 0.5) / u_terrainSize.xy;
		at.y = mix(at.y, 1.0 - at.y, u_terrainRows.w);
		vec2 under = texture2DLod(s_under, at, 0.0).rg;
		float below = wsByte(under.r) + wsByte(under.g) * 256.0;
		float above = wsByte(color.r) + wsByte(color.g) * 256.0;
		float halfmask = u_terrainRows.z;
		float quartermask = u_terrainQuarter.x;
		float result;
		if (params.w < 1.5) {
			result = wsAnd(floor(below / 2.0), halfmask);
		} else if (params.w < 2.5) {
			result = wsAnd(floor(below / 4.0), quartermask) + 3.0 * wsAnd(floor(above / 4.0), quartermask);
		} else if (params.w < 3.5) {
			result = wsAnd(floor(below / 2.0), halfmask) + wsAnd(floor(above / 2.0), halfmask);
		} else {
			result = 3.0 * wsAnd(floor(below / 4.0), quartermask) + wsAnd(floor(above / 4.0), quartermask);
		}
		result = mod(result, 65536.0);
		color = vec2(mod(result, 256.0), floor(result / 256.0)) / 255.0;
	}

	// The software sum is truncated to 16 bits.
	float z = mod(params.z + wsByte(texel.g) + wsByte(texel.a) * 256.0, 65536.0);

	gl_FragColor = vec4(color, mod(z, 256.0) / 255.0, floor(z / 256.0) / 255.0);
	gl_FragDepth = z / 65535.0;
}
