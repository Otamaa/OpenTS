$input v_color0, v_texcoord0

#include <bgfx_shader.sh>
#include "scaler_common.sh"

/*
 * Modes (u_scaleParam.x):
 *   0  blend between neighbouring texels, steepness u_scaleParam.z (used for sharpening alone)
 *   2  Catmull-Rom (B = 0, C = 0.5), 4x4 taps
 *   3  Lanczos2, 4x4 taps, weights normalised
 * Sharpening is the contrast-adaptive 3x3 form of AMD FidelityFX CAS (MIT, Copyright (c) 2019
 * Advanced Micro Devices, Inc.; see thirdparty/licenses/fidelityfx-cas.txt).
 */

// The source texel at t, sharpened when u_scaleParam.y > 0.
vec3 wsTexel(vec2 t)
{
	vec3 e = wsFetch(t).rgb;
	if (u_scaleParam.y <= 0.0) {
		return e;
	}
	vec3 a = wsFetch(t + vec2(-1.0, -1.0)).rgb;
	vec3 b = wsFetch(t + vec2( 0.0, -1.0)).rgb;
	vec3 c = wsFetch(t + vec2( 1.0, -1.0)).rgb;
	vec3 d = wsFetch(t + vec2(-1.0,  0.0)).rgb;
	vec3 f = wsFetch(t + vec2( 1.0,  0.0)).rgb;
	vec3 g = wsFetch(t + vec2(-1.0,  1.0)).rgb;
	vec3 h = wsFetch(t + vec2( 0.0,  1.0)).rgb;
	vec3 i = wsFetch(t + vec2( 1.0,  1.0)).rgb;
	// Soft minimum and maximum: the cross plus the whole 3x3.
	vec3 mn = min(min(min(d, e), min(f, b)), h);
	vec3 mn2 = min(mn, min(min(a, c), min(g, i)));
	mn += mn2;
	vec3 mx = max(max(max(d, e), max(f, b)), h);
	vec3 mx2 = max(mx, max(max(a, c), max(g, i)));
	mx += mx2;
	// Less sharpening where the neighbourhood is already near black or white.
	vec3 amp = clamp(min(mn, 2.0 - mx) / max(mx, vec3_splat(1.0e-5)), 0.0, 1.0);
	amp = sqrt(amp);
	float peak = -1.0 / mix(8.0, 5.0, clamp(u_scaleParam.y, 0.0, 1.0));
	vec3 w = amp * peak;
	vec3 rcpWeight = 1.0 / (1.0 + 4.0 * w);
	return clamp((b * w + d * w + f * w + h * w + e) * rcpWeight, 0.0, 1.0);
}

// One row of the 4x4 kernel: texels x0 - 1 .. x0 + 2 at row y, weighted by wx.
vec3 wsKernelRow(float x0, float y, vec4 wx)
{
	return wx.x * wsTexel(vec2(x0 - 1.0, y)) + wx.y * wsTexel(vec2(x0, y))
		+ wx.z * wsTexel(vec2(x0 + 1.0, y)) + wx.w * wsTexel(vec2(x0 + 2.0, y));
}

float wsLanczos2(float x)
{
	x = abs(x);
	if (x < 1.0e-4) {
		return 1.0;
	}
	if (x >= 2.0) {
		return 0.0;
	}
	float px = 3.14159265 * x;
	return 2.0 * sin(px) * sin(px * 0.5) / (px * px);
}

void main()
{
	vec2 p = v_texcoord0 * u_scaleSize.xy;
	vec3 res;

	if (u_scaleParam.x < 1.5) {
		vec2 q = p - 0.5;
		vec2 b = floor(q);
		vec2 w = clamp((q - b - 0.5) * u_scaleParam.z + 0.5, 0.0, 1.0);
		res = mix(mix(wsTexel(b), wsTexel(b + vec2(1.0, 0.0)), w.x),
			mix(wsTexel(b + vec2(0.0, 1.0)), wsTexel(b + vec2(1.0, 1.0)), w.x), w.y);
	} else {
		vec2 q = p - 0.5;
		vec2 i = floor(q);
		vec2 t = q - i;
		vec2 w0;
		vec2 w1;
		vec2 w2;
		vec2 w3;
		if (u_scaleParam.x < 2.5) {
			w0 = t * (-0.5 + t * (1.0 - 0.5 * t));
			w1 = 1.0 + t * t * (-2.5 + 1.5 * t);
			w2 = t * (0.5 + t * (2.0 - 1.5 * t));
			w3 = t * t * (-0.5 + 0.5 * t);
		} else {
			w0 = vec2(wsLanczos2(t.x + 1.0), wsLanczos2(t.y + 1.0));
			w1 = vec2(wsLanczos2(t.x), wsLanczos2(t.y));
			w2 = vec2(wsLanczos2(1.0 - t.x), wsLanczos2(1.0 - t.y));
			w3 = vec2(wsLanczos2(2.0 - t.x), wsLanczos2(2.0 - t.y));
			vec2 sum = w0 + w1 + w2 + w3;
			w0 /= sum;
			w1 /= sum;
			w2 /= sum;
			w3 /= sum;
		}
		vec4 wx = vec4(w0.x, w1.x, w2.x, w3.x);
		vec3 r0 = wsKernelRow(i.x, i.y - 1.0, wx);
		vec3 r1 = wsKernelRow(i.x, i.y, wx);
		vec3 r2 = wsKernelRow(i.x, i.y + 1.0, wx);
		vec3 r3 = wsKernelRow(i.x, i.y + 2.0, wx);
		res = clamp(w0.y * r0 + w1.y * r1 + w2.y * r2 + w3.y * r3, 0.0, 1.0);
	}

	gl_FragColor = wsCompose(v_texcoord0 * u_scaleSize.xy, res);
}
