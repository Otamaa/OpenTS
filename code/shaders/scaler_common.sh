/*
 * Shared by the scale filters. The source is the game's frame, sampled point.
 *
 * The filters read the battlefield only: where s_layer is opaque the interface covers the
 * frame, and its color is the battlefield beneath. Pixels of the interface, and all of
 * those outside u_scaleWorld, are drawn as ScaleMode draws them.
 *
 * u_scaleSize   x,y source size in texels, z,w window pixels per texel
 * u_scaleParam  x filter mode, y sharpening 0..1, z blend steepness between raw texels
 * u_scaleWorld  x,y first texel of the battlefield, z,w one past its last
 */
SAMPLER2D(s_tex, 0);
SAMPLER2D(s_layer, 1);
uniform vec4 u_scaleSize;
uniform vec4 u_scaleParam;
uniform vec4 u_scaleWorld;

vec4 wsRaw(vec2 t)
{
	vec2 c = clamp(t, vec2_splat(0.0), u_scaleSize.xy - 1.0);
	return texture2DLod(s_tex, (c + 0.5) / u_scaleSize.xy, 0.0);
}

// The battlefield texel at t.
vec4 wsFetch(vec2 t)
{
	vec2 c = clamp(t, u_scaleWorld.xy, u_scaleWorld.zw - 1.0);
	vec2 uv = (c + 0.5) / u_scaleSize.xy;
	vec4 under = texture2DLod(s_layer, uv, 0.0);
	vec4 frame = texture2DLod(s_tex, uv, 0.0);
	return vec4(mix(frame.rgb, under.rgb, step(0.5, under.a)), 1.0);
}

// The window pixel at source position p, given the filtered battlefield color there.
vec4 wsCompose(vec2 p, vec3 filtered)
{
	vec2 t = floor(p);
	bool inside = t.x >= u_scaleWorld.x && t.y >= u_scaleWorld.y && t.x < u_scaleWorld.z && t.y < u_scaleWorld.w;
	float covered = texture2DLod(s_layer, (t + 0.5) / u_scaleSize.xy, 0.0).a;

	vec2 q = p - 0.5;
	vec2 b = floor(q);
	vec2 w = clamp((q - b - 0.5) * u_scaleParam.z + 0.5, 0.0, 1.0);
	vec3 plain = mix(mix(wsRaw(b).rgb, wsRaw(b + vec2(1.0, 0.0)).rgb, w.x),
		mix(wsRaw(b + vec2(0.0, 1.0)).rgb, wsRaw(b + vec2(1.0, 1.0)).rgb, w.x), w.y);

	return vec4(mix(plain, filtered, (inside && covered < 0.5) ? 1.0 : 0.0), 1.0);
}
