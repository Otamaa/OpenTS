/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "perf/perfstats.h"

#include <array>


// Measures where each frame goes. Call it from the main thread only.

enum PerfPhase {
	PERF_LOGIC,			// Object AI and command processing.
	PERF_RENDER,		// Drawing the game.
	PERF_PRESENT,		// Handing the picture to the GPU, with the overlays.
	PERF_WAIT,			// Idle until the next frame is due.
	PERF_OTHER,			// Everything else in the frame.
	PERF_PHASE_COUNT
};


// Finer timings inside a frame. They include whatever they call, so they can overlap.
enum PerfProbe {
	// The parts of the logic tick, in the order they run.
	PERF_PROBE_TRIGGERS,
	PERF_PROBE_ENVIRONMENT,
	PERF_PROBE_TEAMS,
	PERF_PROBE_EFFECTS,
	PERF_PROBE_OBJECTS,
	PERF_PROBE_MAP,
	PERF_PROBE_FACTORIES,
	PERF_PROBE_HOUSES,

	// Object AI by kind. Together they make up PERF_PROBE_OBJECTS.
	PERF_PROBE_UNITS,
	PERF_PROBE_INFANTRY,
	PERF_PROBE_BUILDINGS,
	PERF_PROBE_AIRCRAFT,
	PERF_PROBE_ANIMS,
	PERF_PROBE_BULLETS,
	PERF_PROBE_OTHER_OBJECTS,

	// Expensive searches, wherever they are called from.
	PERF_PROBE_PATHFINDING,
	PERF_PROBE_TARGETING,

	PERF_PROBE_COUNT
};


struct PerfProbeStat
{
	float AverageMs = 0.0f;		// Per logic frame.
	float PeakMs = 0.0f;		// The worst single frame.
	float Calls = 0.0f;			// Per logic frame.
};


struct PerfFrame
{
	int Number = 0;
	float TotalMs = 0.0f;
	std::array<float, PERF_PHASE_COUNT> PhaseMs{};
	std::array<float, PERF_PROBE_COUNT> ProbeMs{};
	std::array<int, PERF_PROBE_COUNT> ProbeCalls{};

	float Work_Ms(void) const { return(TotalMs - PhaseMs[PERF_WAIT]); }
};


// Times a block. A nested scope's time is not counted again in the outer one.
class PerfScope
{
	public:
		explicit PerfScope(PerfPhase phase);
		~PerfScope(void);

		PerfScope(PerfScope const &) = delete;
		PerfScope & operator=(PerfScope const &) = delete;

	private:
		PerfPhase Phase;
		PerfScope * Parent;
		long long Start;
		long long Nested = 0;
};


// Times one call for a probe.
class PerfProbeScope
{
	public:
		explicit PerfProbeScope(PerfProbe probe);
		~PerfProbeScope(void);

		PerfProbeScope(PerfProbeScope const &) = delete;
		PerfProbeScope & operator=(PerfProbeScope const &) = delete;

	private:
		PerfProbe Probe;
		long long Start;
};


// Times consecutive parts of one function.
class PerfLap
{
	public:
		PerfLap(void);

		// Charges the time since the last mark to the probe.
		void Mark(PerfProbe probe);

	private:
		long long Last;
};


void Perf_Frame_End(int framenumber);	// Once per logic frame.
void Perf_Presented(void);				// Once per picture shown.
void Perf_Reset(void);

PerfHistory const & Perf_Logic_Times(void);		// Length of each logic frame.
PerfHistory const & Perf_Work_Times(void);		// The same without the waiting.
PerfHistory const & Perf_Present_Times(void);	// Time between pictures.

PerfFrame Perf_Average_Frame(int frames);		// Mean of the newest frames.
PerfProbeStat Perf_Probe(PerfProbe probe, int frames);
int Perf_Spike_Count(void);
PerfFrame const & Perf_Spike(int index);		// Index 0 is the newest.
