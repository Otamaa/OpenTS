/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "perf/perfmonitor.h"

#include <algorithm>
#include <chrono>


namespace {

// A gap this long is a load, a menu or a debugger stop, not a frame.
constexpr float STALL_MS = 1000.0f;

// A spike works this many times longer than usual, and at least this long.
constexpr float SPIKE_FACTOR = 2.0f;
constexpr float SPIKE_FLOOR_MS = 8.0f;

constexpr int RECENT_FRAMES = 128;
constexpr int SPIKE_SLOTS = 6;

struct MonitorState
{
	PerfHistory Logic;
	PerfHistory Work;
	PerfHistory Present;

	std::array<PerfFrame, RECENT_FRAMES> Recent{};
	int RecentNext = 0;
	int RecentCount = 0;

	std::array<PerfFrame, SPIKE_SLOTS> Spikes{};
	int SpikeNext = 0;
	int SpikeCount = 0;

	std::array<long long, PERF_PHASE_COUNT> Pending{};
	std::array<long long, PERF_PROBE_COUNT> ProbeTime{};
	std::array<int, PERF_PROBE_COUNT> ProbeCalls{};
	long long FrameStart = 0;
	long long LastPresent = 0;
	float UsualWorkMs = 0.0f;
	PerfScope * Current = nullptr;
};

MonitorState _State;


long long Now(void)
{
	using Clock = std::chrono::steady_clock;
	return(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count());
}


float To_Ms(long long nanoseconds)
{
	return((float)nanoseconds / 1000000.0f);
}


//----------------------------------------------------------------------------
// Frame bookkeeping
//----------------------------------------------------------------------------

PerfFrame Build_Frame(int number, long long elapsed)
{
	PerfFrame frame;
	frame.Number = number;
	frame.TotalMs = To_Ms(elapsed);

	float known = 0.0f;
	for (int phase = 0; phase < PERF_OTHER; phase++) {
		frame.PhaseMs[phase] = To_Ms(_State.Pending[phase]);
		known += frame.PhaseMs[phase];
	}
	frame.PhaseMs[PERF_OTHER] = std::max(frame.TotalMs - known, 0.0f);

	for (int probe = 0; probe < PERF_PROBE_COUNT; probe++) {
		frame.ProbeMs[probe] = To_Ms(_State.ProbeTime[probe]);
	}
	frame.ProbeCalls = _State.ProbeCalls;
	return(frame);
}


void Note_Spike(PerfFrame const & frame)
{
	float const work = frame.Work_Ms();
	float const usual = _State.UsualWorkMs;
	_State.UsualWorkMs = (usual == 0.0f) ? work : usual + (work - usual) * 0.05f;

	if (usual == 0.0f || work < SPIKE_FLOOR_MS || work < usual * SPIKE_FACTOR) {
		return;
	}
	_State.Spikes[_State.SpikeNext] = frame;
	_State.SpikeNext = (_State.SpikeNext + 1) % SPIKE_SLOTS;
	_State.SpikeCount = std::min(_State.SpikeCount + 1, SPIKE_SLOTS);
}


void Store_Frame(PerfFrame const & frame)
{
	_State.Logic.Add(frame.TotalMs);
	_State.Work.Add(frame.Work_Ms());

	_State.Recent[_State.RecentNext] = frame;
	_State.RecentNext = (_State.RecentNext + 1) % RECENT_FRAMES;
	_State.RecentCount = std::min(_State.RecentCount + 1, RECENT_FRAMES);

	Note_Spike(frame);
}


void Charge(PerfProbe probe, long long nanoseconds)
{
	_State.ProbeTime[probe] += nanoseconds;
	_State.ProbeCalls[probe]++;
}


// The newest frames first: index 0 is the last one stored.
PerfFrame const & Recent_Frame(int index)
{
	return(_State.Recent[(_State.RecentNext + RECENT_FRAMES - 1 - index) % RECENT_FRAMES]);
}

}	// namespace


//----------------------------------------------------------------------------
// Scopes
//----------------------------------------------------------------------------

PerfScope::PerfScope(PerfPhase phase) :
	Phase(phase),
	Parent(_State.Current),
	Start(Now())
{
	_State.Current = this;
}


PerfScope::~PerfScope(void)
{
	long long const elapsed = Now() - Start;
	_State.Pending[Phase] += elapsed - Nested;
	if (Parent != nullptr) {
		Parent->Nested += elapsed;
	}
	_State.Current = Parent;
}


PerfProbeScope::PerfProbeScope(PerfProbe probe) :
	Probe(probe),
	Start(Now())
{
}


PerfProbeScope::~PerfProbeScope(void)
{
	Charge(Probe, Now() - Start);
}


PerfLap::PerfLap(void) :
	Last(Now())
{
}


void PerfLap::Mark(PerfProbe probe)
{
	long long const now = Now();
	Charge(probe, now - Last);
	Last = now;
}


//----------------------------------------------------------------------------
// Events
//----------------------------------------------------------------------------

void Perf_Frame_End(int framenumber)
{
	long long const now = Now();
	long long const elapsed = now - _State.FrameStart;

	if (_State.FrameStart != 0 && To_Ms(elapsed) < STALL_MS) {
		Store_Frame(Build_Frame(framenumber, elapsed));
	}

	_State.FrameStart = now;
	_State.Pending.fill(0);
	_State.ProbeTime.fill(0);
	_State.ProbeCalls.fill(0);
}


void Perf_Presented(void)
{
	long long const now = Now();
	float const gap = To_Ms(now - _State.LastPresent);

	if (_State.LastPresent != 0 && gap < STALL_MS) {
		_State.Present.Add(gap);
	}
	_State.LastPresent = now;
}


void Perf_Reset(void)
{
	PerfScope * const current = _State.Current;
	_State = MonitorState();
	_State.Current = current;
}


//----------------------------------------------------------------------------
// Queries
//----------------------------------------------------------------------------

PerfHistory const & Perf_Logic_Times(void) { return(_State.Logic); }
PerfHistory const & Perf_Work_Times(void) { return(_State.Work); }
PerfHistory const & Perf_Present_Times(void) { return(_State.Present); }


PerfFrame Perf_Average_Frame(int frames)
{
	PerfFrame average;
	int const count = std::min(frames, _State.RecentCount);
	if (count <= 0) {
		return(average);
	}

	for (int i = 0; i < count; i++) {
		PerfFrame const & frame = Recent_Frame(i);
		average.TotalMs += frame.TotalMs / (float)count;
		for (int phase = 0; phase < PERF_PHASE_COUNT; phase++) {
			average.PhaseMs[phase] += frame.PhaseMs[phase] / (float)count;
		}
	}
	return(average);
}


PerfProbeStat Perf_Probe(PerfProbe probe, int frames)
{
	PerfProbeStat stat;
	int const count = std::min(frames, _State.RecentCount);
	for (int i = 0; i < count; i++) {
		PerfFrame const & frame = Recent_Frame(i);
		stat.AverageMs += frame.ProbeMs[probe] / (float)count;
		stat.PeakMs = std::max(stat.PeakMs, frame.ProbeMs[probe]);
		stat.Calls += (float)frame.ProbeCalls[probe] / (float)count;
	}
	return(stat);
}


int Perf_Spike_Count(void) { return(_State.SpikeCount); }


PerfFrame const & Perf_Spike(int index)
{
	return(_State.Spikes[(_State.SpikeNext + SPIKE_SLOTS - 1 - index) % SPIKE_SLOTS]);
}
