/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "audio/audioeffects.h"

#include <algorithm>
#include <cmath>
#include <numbers>


// Very small values are slow on some processors, so the feedback paths drop them.
static float Flush_Denormal(float value)
{
	return(std::fabs(value) < 1.0e-15f ? 0.0f : value);
}


void AudioBiquadClass::Design(float cutoff, float rate, bool highpass)
{
	if (cutoff <= 0.0f || rate <= 0.0f || cutoff >= rate * 0.49f) {
		Disable();
		return;
	}
	float const omega = 2.0f * std::numbers::pi_v<float> * std::max(cutoff, 10.0f) / rate;
	float const cosine = std::cos(omega);
	float const alpha = std::sin(omega) / std::numbers::sqrt2_v<float>;	// Butterworth.
	float const a0 = 1.0f + alpha;
	float const edge = highpass ? (1.0f + cosine) : (1.0f - cosine);

	B0 = edge * 0.5f / a0;
	B1 = (highpass ? -edge : edge) / a0;
	B2 = B0;
	A1 = -2.0f * cosine / a0;
	A2 = (1.0f - alpha) / a0;
	Active = true;
}


void AudioBiquadClass::Set_Low_Pass(float cutoff, float rate)
{
	Design(cutoff, rate, false);
}


void AudioBiquadClass::Set_High_Pass(float cutoff, float rate)
{
	Design(cutoff, rate, true);
}


void AudioBiquadClass::Disable(void)
{
	Active = false;
	std::ranges::fill(Z1, 0.0f);
	std::ranges::fill(Z2, 0.0f);
}


void AudioBiquadClass::Process(float * samples, unsigned frames, unsigned channels)
{
	if (!Active || channels == 0 || channels > 2) {
		return;
	}
	for (unsigned c = 0; c < channels; c++) {
		float z1 = Z1[c];
		float z2 = Z2[c];
		for (unsigned i = 0; i < frames; i++) {
			float & sample = samples[(size_t)i * channels + c];
			float const in = sample;
			float const out = B0 * in + z1;
			z1 = B1 * in - A1 * out + z2;
			z2 = B2 * in - A2 * out;
			sample = out;
		}
		Z1[c] = Flush_Denormal(z1);
		Z2[c] = Flush_Denormal(z2);
	}
}


static constexpr float ECHO_MAX_SECONDS = 2.0f;


bool AudioEchoClass::Init(unsigned rate)
{
	if (rate == 0) {
		return(false);
	}
	Rate = rate;
	Line.assign((size_t)((float)rate * ECHO_MAX_SECONDS) * 2, 0.0f);
	Position = 0;
	Set(0.25f, 0.35f);
	return(true);
}


void AudioEchoClass::Set(float seconds, float feedback)
{
	if (Line.empty()) {
		return;
	}
	size_t const capacity = Line.size() / 2;
	Delay = std::clamp((size_t)(std::max(seconds, 0.001f) * (float)Rate), (size_t)1, capacity);
	Position %= Delay;
	Feedback = std::clamp(feedback, 0.0f, 0.9f);
}


void AudioEchoClass::Clear(void)
{
	std::ranges::fill(Line, 0.0f);
	Position = 0;
}


float AudioEchoClass::Tail_Seconds(void) const
{
	if (Rate == 0) {
		return(0.0f);
	}
	// Repeats until 60 dB down.
	float const repeats = Feedback > 0.001f ? std::log(0.001f) / std::log(Feedback) : 0.0f;
	return((float)Delay / (float)Rate * (repeats + 1.0f));
}


void AudioEchoClass::Process(float const * input, float * output, unsigned frames)
{
	if (Line.empty()) {
		return;
	}
	for (unsigned i = 0; i < frames; i++) {
		for (unsigned c = 0; c < 2; c++) {
			float & cell = Line[Position * 2 + c];
			float const wet = cell;
			cell = Flush_Denormal(input[i * 2 + c] + wet * Feedback);
			output[i * 2 + c] += wet;
		}
		if (++Position >= Delay) {
			Position = 0;
		}
	}
}


// Line lengths in frames at 44100 Hz, from the public domain Freeverb tuning.
static constexpr int COMB_LENGTHS[] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
static constexpr int ALLPASS_LENGTHS[] = {556, 441, 341, 225};
static constexpr int STEREO_SPREAD = 23;


bool AudioReverbClass::Init(unsigned rate)
{
	if (rate == 0) {
		return(false);
	}
	Rate = rate;
	float const scale = (float)rate / 44100.0f;
	for (int c = 0; c < 2; c++) {
		for (int i = 0; i < COMBS; i++) {
			Comb[c][i].Buffer.assign((size_t)((float)(COMB_LENGTHS[i] + c * STEREO_SPREAD) * scale), 0.0f);
		}
		for (int i = 0; i < ALLPASSES; i++) {
			AllPass[c][i].Buffer.assign((size_t)((float)(ALLPASS_LENGTHS[i] + c * STEREO_SPREAD) * scale), 0.0f);
		}
	}
	Clear();
	return(true);
}


void AudioReverbClass::Set(float room, float damping)
{
	Feedback = 0.7f + std::clamp(room, 0.0f, 1.0f) * 0.28f;
	Damping = std::clamp(damping, 0.0f, 1.0f) * 0.4f;
}


void AudioReverbClass::Clear(void)
{
	for (int c = 0; c < 2; c++) {
		for (LineClass & line : Comb[c]) {
			std::ranges::fill(line.Buffer, 0.0f);
			line.Position = 0;
			line.Store = 0.0f;
		}
		for (LineClass & line : AllPass[c]) {
			std::ranges::fill(line.Buffer, 0.0f);
			line.Position = 0;
		}
	}
}


float AudioReverbClass::Tail_Seconds(void) const
{
	if (Rate == 0) {
		return(0.0f);
	}
	// The longest comb, repeated until 60 dB down.
	float const length = (float)Comb[1][COMBS - 1].Buffer.size() / (float)Rate;
	return(length * std::log(0.001f) / std::log(Feedback) + 0.1f);
}


void AudioReverbClass::Process(float const * input, float * output, unsigned frames)
{
	if (Rate == 0) {
		return;
	}
	for (unsigned i = 0; i < frames; i++) {
		float const feed = (input[i * 2] + input[i * 2 + 1]) * 0.015f;
		for (int c = 0; c < 2; c++) {
			float sum = 0.0f;
			for (LineClass & line : Comb[c]) {
				float const delayed = line.Buffer[line.Position];
				line.Store = Flush_Denormal(delayed * (1.0f - Damping) + line.Store * Damping);
				line.Buffer[line.Position] = feed + line.Store * Feedback;
				line.Position = (line.Position + 1) % line.Buffer.size();
				sum += delayed;
			}
			for (LineClass & line : AllPass[c]) {
				float const delayed = line.Buffer[line.Position];
				line.Buffer[line.Position] = Flush_Denormal(sum + delayed * 0.5f);
				line.Position = (line.Position + 1) % line.Buffer.size();
				sum = delayed - sum;
			}
			output[i * 2 + c] += sum;
		}
	}
}
