/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstddef>
#include <vector>


// A second order filter for interleaved stereo or mono blocks. Never allocates.
class AudioBiquadClass
{
	public:
		void Set_Low_Pass(float cutoff, float rate);
		void Set_High_Pass(float cutoff, float rate);
		void Disable(void);
		bool Is_Active(void) const { return(Active); }
		void Process(float * samples, unsigned frames, unsigned channels);

	private:
		void Design(float cutoff, float rate, bool highpass);

		float B0 = 1.0f;
		float B1 = 0.0f;
		float B2 = 0.0f;
		float A1 = 0.0f;
		float A2 = 0.0f;
		float Z1[2] = {};
		float Z2[2] = {};
		bool Active = false;
};


// A stereo feedback delay used as a send effect. Init allocates, the rest doesn't.
class AudioEchoClass
{
	public:
		bool Init(unsigned rate);
		void Set(float seconds, float feedback);
		void Clear(void);
		float Tail_Seconds(void) const;

		// Adds the wet signal of the stereo input to the stereo output.
		void Process(float const * input, float * output, unsigned frames);

	private:
		std::vector<float> Line;
		size_t Position = 0;
		size_t Delay = 1;
		float Feedback = 0.35f;
		unsigned Rate = 0;
};


// A Schroeder/Moorer reverb (parallel damped combs into series all-passes).
class AudioReverbClass
{
	public:
		bool Init(unsigned rate);
		void Set(float room, float damping);
		void Clear(void);
		float Tail_Seconds(void) const;

		// Adds the wet signal of the stereo input to the stereo output.
		void Process(float const * input, float * output, unsigned frames);

	private:
		static constexpr int COMBS = 8;
		static constexpr int ALLPASSES = 4;

		struct LineClass {
			std::vector<float> Buffer;
			size_t Position = 0;
			float Store = 0.0f;
		};

		LineClass Comb[2][COMBS];
		LineClass AllPass[2][ALLPASSES];
		float Feedback = 0.84f;
		float Damping = 0.2f;
		unsigned Rate = 0;
};
