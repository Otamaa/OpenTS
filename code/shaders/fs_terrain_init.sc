$input v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

SAMPLER2D(s_color, 0);
SAMPLER2D(s_depth, 1);

uniform vec4 u_terrainSize;		// Target width and height.

// Loads the state the software pass started from. Color and depth are 16 bit values
// split into low and high bytes, so no format conversion can alter them.
void main()
{
	vec2 uv = (floor(v_texcoord0.xy) + 0.5) / u_terrainSize.xy;
	vec2 color = texture2DLod(s_color, uv, 0.0).rg;
	vec2 depth = texture2DLod(s_depth, uv, 0.0).rg;
	float z = floor(depth.x * 255.0 + 0.5) + floor(depth.y * 255.0 + 0.5) * 256.0;

	gl_FragColor = vec4(color, depth);
	gl_FragDepth = z / 65535.0;
}
