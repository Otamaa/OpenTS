/*
 * Shared by the scale filters. The source is the game's frame, sampled point.
 *
 * u_scaleSize   x,y source size in texels, z,w window pixels per texel
 * u_scaleParam  x filter mode, y sharpening 0..1, z blend steepness (mode 0 of the basic filter)
 */
SAMPLER2D(s_tex, 0);
uniform vec4 u_scaleSize;
uniform vec4 u_scaleParam;

vec4 wsFetch(vec2 t)
{
	vec2 c = clamp(t, vec2_splat(0.0), u_scaleSize.xy - 1.0);
	return texture2DLod(s_tex, (c + 0.5) / u_scaleSize.xy, 0.0);
}
