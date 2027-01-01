/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>


// Frame time history. Depends on nothing in the engine.

inline constexpr std::size_t PERF_HISTORY = 2048;


struct PerfSummary
{
	std::size_t Count = 0;
	float AverageMs = 0.0f;
	float WorstMs = 0.0f;
	float MedianMs = 0.0f;
	float P99Ms = 0.0f;
	float Fps = 0.0f;
	float Low1Fps = 0.0f;		// Average rate of the slowest 1% of frames.
	float Low01Fps = 0.0f;		// The same for the slowest 0.1%.
};


class PerfHistory
{
	public:
		void Add(float ms)
		{
			Samples[Next] = ms;
			Next = (Next + 1) % PERF_HISTORY;
			Used = std::min(Used + 1, PERF_HISTORY);
		}

		void Clear(void) { Next = 0; Used = 0; }
		std::size_t Count(void) const { return(Used); }

		// Index 0 is the oldest sample.
		float At(std::size_t index) const { return(Samples[(Next + PERF_HISTORY - Used + index) % PERF_HISTORY]); }

		PerfSummary Summarize(void) const
		{
			PerfSummary summary;
			if (Used == 0) {
				return(summary);
			}

			std::array<float, PERF_HISTORY> sorted;
			float total = 0.0f;
			for (std::size_t i = 0; i < Used; i++) {
				sorted[i] = At(i);
				total += sorted[i];
			}
			std::sort(sorted.begin(), sorted.begin() + Used);

			summary.Count = Used;
			summary.AverageMs = total / (float)Used;
			summary.WorstMs = sorted[Used - 1];
			summary.MedianMs = sorted[Used / 2];
			summary.P99Ms = sorted[(Used - 1) * 99 / 100];
			summary.Fps = To_Fps(summary.AverageMs);
			summary.Low1Fps = To_Fps(Slowest_Average(sorted, 100));
			summary.Low01Fps = To_Fps(Slowest_Average(sorted, 1000));
			return(summary);
		}

	private:
		static float To_Fps(float ms) { return(ms > 0.0f ? 1000.0f / ms : 0.0f); }

		// The mean of the slowest 1/divisor of the samples, at least one of them.
		float Slowest_Average(std::array<float, PERF_HISTORY> const & sorted, std::size_t divisor) const
		{
			std::size_t const count = std::max<std::size_t>(Used / divisor, 1);
			float total = 0.0f;
			for (std::size_t i = Used - count; i < Used; i++) {
				total += sorted[i];
			}
			return(total / (float)count);
		}

		std::array<float, PERF_HISTORY> Samples{};
		std::size_t Next = 0;
		std::size_t Used = 0;
};
