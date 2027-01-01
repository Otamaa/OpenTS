$input v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

uniform vec4 u_blendDivide;		// Red, green and blue: drops the bits the surface has no room for.
uniform vec4 u_blendMultiply;	// Puts each channel in its place.

// One pixel of an antialiased line. The sums pass what a float holds exactly, so they are
// done in integers, as the software does them.
void main()
{
	int packed = int(floor(v_texcoord0.x + 0.5));
	int weight = packed / 8;
	int channels = packed - weight * 8;
	int underweight = int(floor(v_texcoord0.y + 0.5));

	int a = int(floor(v_texcoord1.x + 0.5));
	int b = int(floor(v_texcoord1.y + 0.5));
	int c = int(floor(v_texcoord1.z + 0.5));
	int cov = int(floor(v_texcoord1.w + 0.5));

	int ur = a - (a / 256) * 256;
	int ug = a / 256;
	int ub = b - (b / 256) * 256;
	int lr = b / 256;
	int lg = c - (c / 256) * 256;
	int lb = c / 256;

	int red = (channels - (channels / 2) * 2) != 0 ? (cov * (lr * weight + ur * underweight)) / 32768 : ur;
	int green = (channels / 2 - (channels / 4) * 2) != 0 ? (cov * (lg * weight + ug * underweight)) / 32768 : ug;
	int blue = channels / 4 != 0 ? (cov * (lb * weight + ub * underweight)) / 32768 : ub;

	float pixel = floor(min(float(red), 255.0) / u_blendDivide.x) * u_blendMultiply.x
		+ floor(min(float(green), 255.0) / u_blendDivide.y) * u_blendMultiply.y
		+ floor(min(float(blue), 255.0) / u_blendDivide.z) * u_blendMultiply.z;

	gl_FragColor = vec4(mod(pixel, 256.0) / 255.0, floor(pixel / 256.0) / 255.0, 0.0, 1.0);
}
