$input v_color0, v_texcoord0

#include <bgfx_shader.sh>
#include "scaler_common.sh"

/*
 * Scale filter: xBRZ freescale, ported from libretro
 * slang-shaders edge-smoothing/xbrz/shaders/xbrz-freescale.slang and evaluated per screen pixel at
 * any zoom. Uniforms: scaler_common.sh.
 *
 * Hyllian's xBR-vertex code and texel mapping
 *
 * Copyright (C) 2011/2016 Hyllian - sergiogdb@gmail.com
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
 *
 * This shader also uses code and/or concepts from xBRZ as it appears in the Desmume source code.
 * The license for which is as follows:
 *
 * This file is part of the HqMAME project. It is distributed under GNU General Public License:
 * http://www.gnu.org/licenses/gpl-3.0
 * Copyright (C) Zenju (zenju AT gmx DOT de) - All Rights Reserved
 *
 * Additionally and as a special exception, the author gives permission to link the code of this
 * program with the MAME library (or with modified versions of MAME that use the same license as
 * MAME), and distribute linked combinations including the two. You must obey the GNU General
 * Public License in all respects for all of the code used other than MAME. If you modify this
 * file, you may extend this exception to your version of the file, but you are not obligated to
 * do so. If you do not wish to do so, delete this exception statement from your version.
 */

float DistYCbCr(vec3 pixA, vec3 pixB)
{
	vec3 w = vec3(0.2627, 0.6780, 0.0593);
	float scaleB = 0.5 / (1.0 - w.b);
	float scaleR = 0.5 / (1.0 - w.r);
	vec3 diff = pixA - pixB;
	float Y = dot(diff, w);
	float Cb = scaleB * (diff.b - Y);
	float Cr = scaleR * (diff.r - Y);
	return sqrt(Y * Y + Cb * Cb + Cr * Cr);
}

bool IsPixEqual(vec3 pixA, vec3 pixB)
{
	return DistYCbCr(pixA, pixB) < 30.0 / 255.0;
}

bool ceq(vec3 a, vec3 b)
{
	return dot(abs(a - b), vec3(1.0, 1.0, 1.0)) < 1.0e-6;
}

float get_left_ratio(vec2 center, vec2 origin, vec2 direction, vec2 scale)
{
	vec2 P0 = center - origin;
	vec2 proj = direction * (dot(P0, direction) / dot(direction, direction));
	vec2 distv = P0 - proj;
	vec2 orth = vec2(-direction.y, direction.x);
	float side = sign(dot(P0, orth));
	float v = side * length(distv * scale);
	return smoothstep(-0.70710678, 0.70710678, v);
}

void main()
{
	vec2 p = v_texcoord0 * u_scaleSize.xy;
	vec2 o = floor(p);
	vec3 E0 = wsFetch(o).rgb;
	vec2 scale = u_scaleSize.zw;
	vec2 pos = (p - o) - vec2(0.5, 0.5);

	vec3 A = wsFetch(o + vec2(-1.0, -1.0)).rgb;
	vec3 B = wsFetch(o + vec2( 0.0, -1.0)).rgb;
	vec3 C = wsFetch(o + vec2( 1.0, -1.0)).rgb;
	vec3 D = wsFetch(o + vec2(-1.0,  0.0)).rgb;
	vec3 E = E0;
	vec3 F = wsFetch(o + vec2( 1.0,  0.0)).rgb;
	vec3 G = wsFetch(o + vec2(-1.0,  1.0)).rgb;
	vec3 H = wsFetch(o + vec2( 0.0,  1.0)).rgb;
	vec3 I = wsFetch(o + vec2( 1.0,  1.0)).rgb;
	vec3 P02  = wsFetch(o + vec2( 0.0,  2.0)).rgb;
	vec3 P20  = wsFetch(o + vec2( 2.0,  0.0)).rgb;
	vec3 P12  = wsFetch(o + vec2( 1.0,  2.0)).rgb;
	vec3 P21  = wsFetch(o + vec2( 2.0,  1.0)).rgb;
	vec3 Pm21 = wsFetch(o + vec2(-2.0,  1.0)).rgb;
	vec3 Pm12 = wsFetch(o + vec2(-1.0,  2.0)).rgb;
	vec3 Pm20 = wsFetch(o + vec2(-2.0,  0.0)).rgb;
	vec3 P1m2 = wsFetch(o + vec2( 1.0, -2.0)).rgb;
	vec3 P2m1 = wsFetch(o + vec2( 2.0, -1.0)).rgb;
	vec3 P0m2 = wsFetch(o + vec2( 0.0, -2.0)).rgb;
	vec3 Pm2m1 = wsFetch(o + vec2(-2.0, -1.0)).rgb;
	vec3 Pm1m2 = wsFetch(o + vec2(-1.0, -2.0)).rgb;

	// Blend results: 0 none, 1 normal, 2 dominant. x|y over w|z.
	vec4 blendResult = vec4(0.0, 0.0, 0.0, 0.0);

	if (!((ceq(E, F) && ceq(H, I)) || (ceq(E, H) && ceq(F, I)))) {
		float dist_H_F = DistYCbCr(G, E) + DistYCbCr(E, C) + DistYCbCr(P02, I) + DistYCbCr(I, P20) + (4.0 * DistYCbCr(H, F));
		float dist_E_I = DistYCbCr(D, H) + DistYCbCr(H, P12) + DistYCbCr(B, F) + DistYCbCr(F, P21) + (4.0 * DistYCbCr(E, I));
		bool dominantGradient = (3.6 * dist_H_F) < dist_E_I;
		blendResult.z = ((dist_H_F < dist_E_I) && !ceq(E, F) && !ceq(E, H)) ? (dominantGradient ? 2.0 : 1.0) : 0.0;
	}
	if (!((ceq(D, E) && ceq(G, H)) || (ceq(D, G) && ceq(E, H)))) {
		float dist_G_E = DistYCbCr(Pm21, D) + DistYCbCr(D, B) + DistYCbCr(Pm12, H) + DistYCbCr(H, F) + (4.0 * DistYCbCr(G, E));
		float dist_D_H = DistYCbCr(Pm20, G) + DistYCbCr(G, P02) + DistYCbCr(A, E) + DistYCbCr(E, I) + (4.0 * DistYCbCr(D, H));
		bool dominantGradient = (3.6 * dist_D_H) < dist_G_E;
		blendResult.w = ((dist_G_E > dist_D_H) && !ceq(E, D) && !ceq(E, H)) ? (dominantGradient ? 2.0 : 1.0) : 0.0;
	}
	if (!((ceq(B, C) && ceq(E, F)) || (ceq(B, E) && ceq(C, F)))) {
		float dist_E_C = DistYCbCr(D, B) + DistYCbCr(B, P1m2) + DistYCbCr(H, F) + DistYCbCr(F, P2m1) + (4.0 * DistYCbCr(E, C));
		float dist_B_F = DistYCbCr(A, E) + DistYCbCr(E, I) + DistYCbCr(P0m2, C) + DistYCbCr(C, P20) + (4.0 * DistYCbCr(B, F));
		bool dominantGradient = (3.6 * dist_B_F) < dist_E_C;
		blendResult.y = ((dist_E_C > dist_B_F) && !ceq(E, B) && !ceq(E, F)) ? (dominantGradient ? 2.0 : 1.0) : 0.0;
	}
	if (!((ceq(A, B) && ceq(D, E)) || (ceq(A, D) && ceq(B, E)))) {
		float dist_D_B = DistYCbCr(Pm20, A) + DistYCbCr(A, P0m2) + DistYCbCr(G, E) + DistYCbCr(E, C) + (4.0 * DistYCbCr(D, B));
		float dist_A_E = DistYCbCr(Pm2m1, D) + DistYCbCr(D, H) + DistYCbCr(Pm1m2, B) + DistYCbCr(B, F) + (4.0 * DistYCbCr(A, E));
		bool dominantGradient = (3.6 * dist_D_B) < dist_A_E;
		blendResult.x = ((dist_D_B < dist_A_E) && !ceq(E, D) && !ceq(E, B)) ? (dominantGradient ? 2.0 : 1.0) : 0.0;
	}

	vec3 res = E;

	if (blendResult.z > 0.5) {
		float dist_F_G = DistYCbCr(F, G);
		float dist_H_C = DistYCbCr(H, C);
		bool doLineBlend = (blendResult.z > 1.5 ||
			!((blendResult.y > 0.5 && !IsPixEqual(E, G)) || (blendResult.w > 0.5 && !IsPixEqual(E, C)) ||
			(IsPixEqual(G, H) && IsPixEqual(H, I) && IsPixEqual(I, F) && IsPixEqual(F, C) && !IsPixEqual(E, I))));
		vec2 origin = vec2(0.0, 0.70710678);
		vec2 direction = vec2(1.0, -1.0);
		if (doLineBlend) {
			bool haveShallowLine = (2.2 * dist_F_G <= dist_H_C) && !ceq(E, G) && !ceq(D, G);
			bool haveSteepLine = (2.2 * dist_H_C <= dist_F_G) && !ceq(E, C) && !ceq(B, C);
			origin = haveShallowLine ? vec2(0.0, 0.25) : vec2(0.0, 0.5);
			direction.x += haveShallowLine ? 1.0 : 0.0;
			direction.y -= haveSteepLine ? 1.0 : 0.0;
		}
		vec3 blendPix = mix(H, F, step(DistYCbCr(E, F), DistYCbCr(E, H)));
		res = mix(res, blendPix, get_left_ratio(pos, origin, direction, scale));
	}
	if (blendResult.w > 0.5) {
		float dist_H_A = DistYCbCr(H, A);
		float dist_D_I = DistYCbCr(D, I);
		bool doLineBlend = (blendResult.w > 1.5 ||
			!((blendResult.z > 0.5 && !IsPixEqual(E, A)) || (blendResult.x > 0.5 && !IsPixEqual(E, I)) ||
			(IsPixEqual(A, D) && IsPixEqual(D, G) && IsPixEqual(G, H) && IsPixEqual(H, I) && !IsPixEqual(E, G))));
		vec2 origin = vec2(-0.70710678, 0.0);
		vec2 direction = vec2(1.0, 1.0);
		if (doLineBlend) {
			bool haveShallowLine = (2.2 * dist_H_A <= dist_D_I) && !ceq(E, A) && !ceq(B, A);
			bool haveSteepLine = (2.2 * dist_D_I <= dist_H_A) && !ceq(E, I) && !ceq(F, I);
			origin = haveShallowLine ? vec2(-0.25, 0.0) : vec2(-0.5, 0.0);
			direction.y += haveShallowLine ? 1.0 : 0.0;
			direction.x += haveSteepLine ? 1.0 : 0.0;
		}
		vec3 blendPix = mix(H, D, step(DistYCbCr(E, D), DistYCbCr(E, H)));
		res = mix(res, blendPix, get_left_ratio(pos, origin, direction, scale));
	}
	if (blendResult.y > 0.5) {
		float dist_B_I = DistYCbCr(B, I);
		float dist_F_A = DistYCbCr(F, A);
		bool doLineBlend = (blendResult.y > 1.5 ||
			!((blendResult.x > 0.5 && !IsPixEqual(E, I)) || (blendResult.z > 0.5 && !IsPixEqual(E, A)) ||
			(IsPixEqual(I, F) && IsPixEqual(F, C) && IsPixEqual(C, B) && IsPixEqual(B, A) && !IsPixEqual(E, C))));
		vec2 origin = vec2(0.70710678, 0.0);
		vec2 direction = vec2(-1.0, -1.0);
		if (doLineBlend) {
			bool haveShallowLine = (2.2 * dist_B_I <= dist_F_A) && !ceq(E, I) && !ceq(H, I);
			bool haveSteepLine = (2.2 * dist_F_A <= dist_B_I) && !ceq(E, A) && !ceq(D, A);
			origin = haveShallowLine ? vec2(0.25, 0.0) : vec2(0.5, 0.0);
			direction.y -= haveShallowLine ? 1.0 : 0.0;
			direction.x -= haveSteepLine ? 1.0 : 0.0;
		}
		vec3 blendPix = mix(F, B, step(DistYCbCr(E, B), DistYCbCr(E, F)));
		res = mix(res, blendPix, get_left_ratio(pos, origin, direction, scale));
	}
	if (blendResult.x > 0.5) {
		float dist_D_C = DistYCbCr(D, C);
		float dist_B_G = DistYCbCr(B, G);
		bool doLineBlend = (blendResult.x > 1.5 ||
			!((blendResult.w > 0.5 && !IsPixEqual(E, C)) || (blendResult.y > 0.5 && !IsPixEqual(E, G)) ||
			(IsPixEqual(C, B) && IsPixEqual(B, A) && IsPixEqual(A, D) && IsPixEqual(D, G) && !IsPixEqual(E, A))));
		vec2 origin = vec2(0.0, -0.70710678);
		vec2 direction = vec2(-1.0, 1.0);
		if (doLineBlend) {
			bool haveShallowLine = (2.2 * dist_D_C <= dist_B_G) && !ceq(E, C) && !ceq(F, C);
			bool haveSteepLine = (2.2 * dist_B_G <= dist_D_C) && !ceq(E, G) && !ceq(H, G);
			origin = haveShallowLine ? vec2(0.0, -0.25) : vec2(0.0, -0.5);
			direction.x -= haveShallowLine ? 1.0 : 0.0;
			direction.y += haveSteepLine ? 1.0 : 0.0;
		}
		vec3 blendPix = mix(D, B, step(DistYCbCr(E, B), DistYCbCr(E, D)));
		res = mix(res, blendPix, get_left_ratio(pos, origin, direction, scale));
	}

	gl_FragColor = wsCompose(v_texcoord0 * u_scaleSize.xy, res);
}
