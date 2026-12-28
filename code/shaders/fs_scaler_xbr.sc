$input v_color0, v_texcoord0

#include <bgfx_shader.sh>
#include "scaler_common.sh"

/*
 * Scale filter: Hyllian's xBR-lv2, ported from libretro
 * slang-shaders edge-smoothing/xbr/shaders/xbr-lv2-standalone.slang (corner C, threshold 0.32,
 * coefficient 0.30), evaluated per screen pixel at any zoom. Uniforms: scaler_common.sh.
 *
 * Modes (u_scaleParam.x):
 *   0  hard edges (the NOBLEND form)
 *   1  anti-aliased edges, the band 2 / zoom texels wide (freescale)
 *
 * xBR-lv2: Copyright (C) 2011-2022 Hyllian - sergiogdb@gmail.com
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software
 * and associated documentation files (the "Software"), to deal in the Software without
 * restriction, including without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all copies or
 * substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING
 * BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
 * DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

float xd(vec3 A, vec3 B)
{
	return dot(abs(A - B), vec3(0.2627, 0.6780, 0.0593));
}

vec4 d4(vec3 a0, vec3 a1, vec3 a2, vec3 a3, vec3 b0, vec3 b1, vec3 b2, vec3 b3)
{
	return vec4(xd(a0, b0), xd(a1, b1), xd(a2, b2), xd(a3, b3));
}

float enc(vec3 c)
{
	return dot(c, vec3(65536.0, 256.0, 1.0));
}

vec4 df4(vec4 a, vec4 b)
{
	return step(1.0e-5, abs(a - b));
}

void main()
{
	vec2 p = v_texcoord0 * u_scaleSize.xy;
	vec2 o = floor(p);
		vec2 fp = p - o;

	//    A1 B1 C1
	// A0  A  B  C C4
	// D0  D  E  F F4
	// G0  G  H  I I4
	//    G5 H5 I5
	vec3 A1 = wsFetch(o + vec2(-1.0, -2.0)).rgb;
	vec3 B1 = wsFetch(o + vec2( 0.0, -2.0)).rgb;
	vec3 C1 = wsFetch(o + vec2( 1.0, -2.0)).rgb;
	vec3 A  = wsFetch(o + vec2(-1.0, -1.0)).rgb;
	vec3 B  = wsFetch(o + vec2( 0.0, -1.0)).rgb;
	vec3 C  = wsFetch(o + vec2( 1.0, -1.0)).rgb;
	vec3 D  = wsFetch(o + vec2(-1.0,  0.0)).rgb;
	vec3 E  = wsFetch(o).rgb;
	vec3 F  = wsFetch(o + vec2( 1.0,  0.0)).rgb;
	vec3 G  = wsFetch(o + vec2(-1.0,  1.0)).rgb;
	vec3 H  = wsFetch(o + vec2( 0.0,  1.0)).rgb;
	vec3 I  = wsFetch(o + vec2( 1.0,  1.0)).rgb;
	vec3 G5 = wsFetch(o + vec2(-1.0,  2.0)).rgb;
	vec3 H5 = wsFetch(o + vec2( 0.0,  2.0)).rgb;
	vec3 I5 = wsFetch(o + vec2( 1.0,  2.0)).rgb;
	vec3 A0 = wsFetch(o + vec2(-2.0, -1.0)).rgb;
	vec3 D0 = wsFetch(o + vec2(-2.0,  0.0)).rgb;
	vec3 G0 = wsFetch(o + vec2(-2.0,  1.0)).rgb;
	vec3 C4 = wsFetch(o + vec2( 2.0, -1.0)).rgb;
	vec3 F4 = wsFetch(o + vec2( 2.0,  0.0)).rgb;
	vec3 I4 = wsFetch(o + vec2( 2.0,  1.0)).rgb;

	vec4 b_ = vec4(enc(B), enc(D), enc(H), enc(F));
	vec4 c_ = vec4(enc(C), enc(A), enc(G), enc(I));
	vec4 d_ = b_.yzwx;
	vec4 e_ = vec4_splat(enc(E));
	vec4 f_ = b_.wxyz;
	vec4 g_ = c_.zwxy;
	vec4 h_ = b_.zwxy;

	vec4 Ao = vec4( 1.0, -1.0, -1.0, 1.0);
	vec4 Bo = vec4( 1.0,  1.0, -1.0,-1.0);
	vec4 Co = vec4( 1.5,  0.5, -0.5, 0.5);
	vec4 Ax = vec4( 1.0, -1.0, -1.0, 1.0);
	vec4 Bx = vec4( 0.5,  2.0, -0.5,-2.0);
	vec4 Cx = vec4( 1.0,  1.0, -0.5, 0.0);
	vec4 Ay = vec4( 1.0, -1.0, -1.0, 1.0);
	vec4 By = vec4( 2.0,  0.5, -2.0,-0.5);
	vec4 Cy = vec4( 2.0,  0.0, -1.0, 0.5);
	vec4 Ci = vec4_splat(0.25);
	vec4 one = vec4_splat(1.0);
	float thr = 0.32;
	float lv2_cf = 0.30 + 2.0;

	vec4 fx   = Ao * fp.y + Bo * fp.x;
	vec4 fx_l = Ax * fp.y + Bx * fp.x;
	vec4 fx_u = Ay * fp.y + By * fp.x;

	vec4 irlv0 = df4(e_, f_) * df4(e_, h_);

	vec4 eq_fb  = step(d4(F, B, D, H, B, D, H, F), vec4_splat(thr));
	vec4 eq_fc  = step(d4(F, B, D, H, C, A, G, I), vec4_splat(thr));
	vec4 eq_hd  = step(d4(H, F, B, D, D, H, F, B), vec4_splat(thr));
	vec4 eq_hg  = step(d4(H, F, B, D, G, I, C, A), vec4_splat(thr));
	vec4 eq_ei  = step(d4(E, E, E, E, I, C, A, G), vec4_splat(thr));
	vec4 eq_ff4 = step(d4(F, B, D, H, F4, B1, D0, H5), vec4_splat(thr));
	vec4 eq_fi4 = step(d4(F, B, D, H, I4, C1, A0, G5), vec4_splat(thr));
	vec4 eq_hh5 = step(d4(H, F, B, D, H5, F4, B1, D0), vec4_splat(thr));
	vec4 eq_hi5 = step(d4(H, F, B, D, I5, C4, A1, G0), vec4_splat(thr));
	vec4 eq_eg  = step(d4(E, E, E, E, G, I, C, A), vec4_splat(thr));
	vec4 eq_ec  = step(d4(E, E, E, E, C, A, G, I), vec4_splat(thr));

	// Corner C.
	vec4 irlv1 = clamp(irlv0 * ((one - eq_fb) * (one - eq_fc) + (one - eq_hd) * (one - eq_hg)
		+ eq_ei * ((one - eq_ff4) * (one - eq_fi4) + (one - eq_hh5) * (one - eq_hi5)) + eq_eg + eq_ec), 0.0, 1.0);

	vec4 irlv2l = df4(e_, g_) * df4(d_, g_);
	vec4 irlv2u = df4(e_, c_) * df4(b_, c_);

	vec4 fx45i;
	vec4 fx45;
	vec4 fx30;
	vec4 fx60;
	if (u_scaleParam.x > 0.5 && u_scaleParam.x < 1.5) {
		float aa = 2.0 / u_scaleSize.zw.x;
		vec4 delta = vec4_splat(aa);
		vec4 deltaL = vec4(0.5, 1.0, 0.5, 1.0) * aa;
		vec4 deltaU = deltaL.yxwz;
		fx45i = clamp(0.5 + (fx   - Co - Ci) / delta,  0.0, 1.0);
		fx45  = clamp(0.5 + (fx   - Co     ) / delta,  0.0, 1.0);
		fx30  = clamp(0.5 + (fx_l - Cx     ) / deltaL, 0.0, 1.0);
		fx60  = clamp(0.5 + (fx_u - Cy     ) / deltaU, 0.0, 1.0);
	} else {
		fx45i = one - step(fx,   Co + Ci);
		fx45  = one - step(fx,   Co);
		fx30  = one - step(fx_l, Cx);
		fx60  = one - step(fx_u, Cy);
	}

	vec4 wd1 = d4(E, E, E, E, C, A, G, I) + d4(E, E, E, E, G, I, C, A) + d4(I, C, A, G, H5, F4, B1, D0)
		+ d4(I, C, A, G, F4, B1, D0, H5) + 4.0 * d4(H, F, B, D, F, B, D, H);
	vec4 wd2 = d4(H, F, B, D, D, H, F, B) + d4(H, F, B, D, I5, C4, A1, G0) + d4(F, B, D, H, I4, C1, A0, G5)
		+ d4(F, B, D, H, B, D, H, F) + 4.0 * d4(E, E, E, E, I, C, A, G);

	vec4 d_fg = d4(F, B, D, H, G, I, C, A);
	vec4 d_hc = d4(H, F, B, D, C, A, G, I);

	vec4 edri  = step(wd1, wd2) * irlv0;
	vec4 edr   = (one - step(wd2, wd1)) * irlv1 * (one - edri.yzwx * edri.wxyz);
	vec4 edr_l = step(lv2_cf * d_fg, d_hc) * irlv2l * edr * ((one - edri.yzwx) * eq_ec);
	vec4 edr_u = step(lv2_cf * d_hc, d_fg) * irlv2u * edr * ((one - edri.wxyz) * eq_eg);

	fx45i = edri  * fx45i;
	fx45  = edr   * fx45;
	fx30  = edr_l * fx30;
	fx60  = edr_u * fx60;

	vec4 px = step(d4(E, E, E, E, F, B, D, H), d4(E, E, E, E, H, F, B, D));
	vec4 maximos = max(max(fx30, fx60), max(fx45, fx45i));

	vec3 res1 = mix(E, mix(H, F, px.x), maximos.x);
	vec3 res2 = mix(E, mix(B, D, px.z), maximos.z);
	vec3 res1a = mix(res1, res2, step(xd(E, res1), xd(E, res2)));
	res1 = mix(E, mix(F, B, px.y), maximos.y);
	res2 = mix(E, mix(D, H, px.w), maximos.w);
	vec3 res1b = mix(res1, res2, step(xd(E, res1), xd(E, res2)));
	vec3 res = mix(res1a, res1b, step(xd(E, res1a), xd(E, res1b)));

	gl_FragColor = wsCompose(v_texcoord0 * u_scaleSize.xy, res);
}
