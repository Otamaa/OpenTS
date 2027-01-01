/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "perf/perfoverlay.h"

#include "_logic.h"
#include "_rect.h"
#include "building.h"
#include "globals.h"
#include "mempool.h"
#include "logic.h"
#include "perf/perfmonitor.h"
#include "video.h"
#include "win.h"

#include <array>
#include <cstdio>
#include <vector>
#include <imgui.h>
#include <psapi.h>


namespace {

// The numbers stay still long enough to be read, and redrawing costs little.
constexpr unsigned int REFRESH_MS = 250;
constexpr int PHASE_FRAMES = 60;
constexpr int GRAPH_SAMPLES = 240;
constexpr int POOL_ROWS = 12;

struct PoolRow
{
	char const * Name;
	std::size_t BlockSize;
	int Used;
	int Peak;
	int Capacity;

	std::size_t Used_Bytes(void) const { return((std::size_t)Used * BlockSize); }
	std::size_t Held_Bytes(void) const { return((std::size_t)Capacity * BlockSize); }
};

// Top left is left out, as that is where chat and game messages go.
enum OverlayCorner {
	CORNER_BOTTOM_LEFT,
	CORNER_BOTTOM_RIGHT,
	CORNER_TOP_RIGHT,
	CORNER_COUNT
};

struct OverlaySnapshot
{
	PerfSummary Present;
	PerfSummary Logic;
	PerfSummary Work;
	PerfFrame Average;
	std::array<float, GRAPH_SAMPLES> Graph{};
	int GraphCount = 0;
	std::array<PerfProbeStat, PERF_PROBE_COUNT> Probes{};
	std::vector<PoolRow> Pools;		// Largest first.
	std::size_t PoolUsedBytes = 0;
	std::size_t PoolHeldBytes = 0;
	float WorkingSetMb = 0.0f;
	float PeakWorkingSetMb = 0.0f;
	float PrivateMb = 0.0f;
};

PerfOverlayMode _Mode = PERF_OVERLAY_OFF;
OverlayCorner _Corner = CORNER_BOTTOM_LEFT;
OverlaySnapshot _Snapshot;
unsigned int _LastRefresh = 0;
unsigned int _LastRedraw = 0;

char const * const _PhaseNames[PERF_PHASE_COUNT] = { "Logic", "Render", "Present", "Wait", "Other" };

char const * const _ProbeNames[PERF_PROBE_COUNT] = {
	"Triggers", "Environment", "Teams", "Effects", "Object AI", "Map", "Factories", "Houses",
	"Units", "Infantry", "Buildings", "Aircraft", "Anims", "Bullets", "Others",
	"Pathfinding", "Targeting"
};


//----------------------------------------------------------------------------
// Sampling
//----------------------------------------------------------------------------

float To_Mb(std::size_t bytes)
{
	return((float)bytes / (1024.0f * 1024.0f));
}


void Sample_Process_Memory(void)
{
	PROCESS_MEMORY_COUNTERS_EX counters{};
	if (!GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&counters, sizeof(counters))) {
		return;
	}
	_Snapshot.WorkingSetMb = To_Mb(counters.WorkingSetSize);
	_Snapshot.PeakWorkingSetMb = To_Mb(counters.PeakWorkingSetSize);
	_Snapshot.PrivateMb = To_Mb(counters.PrivateUsage);
}


void Sample_Pools(void)
{
	_Snapshot.Pools.clear();
	_Snapshot.PoolUsedBytes = 0;
	_Snapshot.PoolHeldBytes = 0;

	for (MemoryPool const * pool = MemoryPoolFactory::First_Pool(); pool != nullptr; pool = pool->Next_Pool()) {
		PoolRow const row = { pool->Name(), pool->Block_Size(), pool->Used_Count(), pool->Peak_Count(), pool->Capacity() };
		_Snapshot.PoolUsedBytes += row.Used_Bytes();
		_Snapshot.PoolHeldBytes += row.Held_Bytes();
		_Snapshot.Pools.push_back(row);
	}
	std::sort(_Snapshot.Pools.begin(), _Snapshot.Pools.end(),
		[](PoolRow const & a, PoolRow const & b) { return(a.Held_Bytes() > b.Held_Bytes()); });
}


void Sample_Probes(void)
{
	for (int probe = 0; probe < PERF_PROBE_COUNT; probe++) {
		_Snapshot.Probes[probe] = Perf_Probe((PerfProbe)probe, PHASE_FRAMES);
	}
}


void Copy_Graph(PerfHistory const & history)
{
	std::size_t const count = std::min<std::size_t>(history.Count(), GRAPH_SAMPLES);
	for (std::size_t i = 0; i < count; i++) {
		_Snapshot.Graph[i] = history.At(history.Count() - count + i);
	}
	_Snapshot.GraphCount = (int)count;
}


void Refresh_Snapshot(void)
{
	unsigned int const now = timeGetTime();
	if (_LastRefresh != 0 && now - _LastRefresh < REFRESH_MS) {
		return;
	}
	_LastRefresh = now;

	_Snapshot.Present = Perf_Present_Times().Summarize();
	_Snapshot.Logic = Perf_Logic_Times().Summarize();
	_Snapshot.Work = Perf_Work_Times().Summarize();
	_Snapshot.Average = Perf_Average_Frame(PHASE_FRAMES);
	Copy_Graph(Perf_Work_Times());
	Sample_Probes();
	Sample_Pools();
	Sample_Process_Memory();
}


//----------------------------------------------------------------------------
// Sections
//----------------------------------------------------------------------------

ImVec4 Rate_Color(float fps, float target)
{
	if (fps >= target * 0.95f) return(ImVec4(0.4f, 1.0f, 0.4f, 1.0f));
	if (fps >= target * 0.75f) return(ImVec4(1.0f, 0.85f, 0.3f, 1.0f));
	return(ImVec4(1.0f, 0.4f, 0.4f, 1.0f));
}


void Draw_Headline(void)
{
	unsigned int const interval = Video_Present_Interval();
	float const target = interval > 0 ? 1000.0f / (float)interval : 60.0f;

	ImGui::TextColored(Rate_Color(_Snapshot.Present.Fps, target), "FPS %.0f", _Snapshot.Present.Fps);
	ImGui::SameLine();
	ImGui::Text("1%% low %.0f   0.1%% low %.0f", _Snapshot.Present.Low1Fps, _Snapshot.Present.Low01Fps);
	ImGui::Text("Logic %.0f/s   work %.2f ms (99%%: %.2f)", _Snapshot.Logic.Fps, _Snapshot.Work.AverageMs, _Snapshot.Work.P99Ms);
}


void Draw_Rate_Row(char const * name, PerfSummary const & summary)
{
	ImGui::TableNextRow();
	ImGui::TableNextColumn();
	ImGui::TextUnformatted(name);
	for (float value : { summary.AverageMs, summary.MedianMs, summary.P99Ms, summary.WorstMs }) {
		ImGui::TableNextColumn();
		ImGui::Text("%.2f", value);
	}
}


void Draw_Rate_Table(void)
{
	if (!ImGui::BeginTable("times", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingFixedFit)) {
		return;
	}
	for (char const * column : { "ms", "average", "median", "99%", "worst" }) {
		ImGui::TableSetupColumn(column);
	}
	ImGui::TableHeadersRow();
	Draw_Rate_Row("Picture gap", _Snapshot.Present);
	Draw_Rate_Row("Logic frame", _Snapshot.Logic);
	Draw_Rate_Row("Work only", _Snapshot.Work);
	ImGui::EndTable();
}


void Draw_Graph(void)
{
	ImGui::Text("Work per logic frame, last %d", _Snapshot.GraphCount);
	ImGui::PlotLines("##work", _Snapshot.Graph.data(), _Snapshot.GraphCount, 0, nullptr,
		0.0f, std::max(_Snapshot.Work.P99Ms * 1.5f, 1.0f), ImVec2(-1.0f, ImGui::GetTextLineHeight() * 4.0f));
}


void Draw_Phases(void)
{
	float const total = _Snapshot.Average.TotalMs;
	for (int phase = 0; phase < PERF_PHASE_COUNT; phase++) {
		float const ms = _Snapshot.Average.PhaseMs[phase];
		char label[64];
		std::snprintf(label, sizeof(label), "%.2f ms", ms);
		ImGui::ProgressBar(total > 0.0f ? ms / total : 0.0f, ImVec2(ImGui::GetFontSize() * 14.0f, 0.0f), label);
		ImGui::SameLine();
		ImGui::TextUnformatted(_PhaseNames[phase]);
	}
}


void Draw_Spikes(void)
{
	ImGui::TextUnformatted("Latest spikes (work at twice the usual)");
	if (Perf_Spike_Count() == 0) {
		ImGui::TextDisabled("none");
		return;
	}
	for (int i = 0; i < Perf_Spike_Count(); i++) {
		PerfFrame const & spike = Perf_Spike(i);
		ImGui::Text("frame %d: %.1f ms  (logic %.1f, render %.1f, present %.1f, other %.1f)", spike.Number, spike.Work_Ms(),
			spike.PhaseMs[PERF_LOGIC], spike.PhaseMs[PERF_RENDER], spike.PhaseMs[PERF_PRESENT], spike.PhaseMs[PERF_OTHER]);
	}
}


//----------------------------------------------------------------------------
// Simulation page
//----------------------------------------------------------------------------

bool Begin_Probe_Table(char const * id, char const * title)
{
	if (!ImGui::BeginTable(id, 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
		return(false);
	}
	ImGui::TableSetupColumn(title, ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 9.0f);
	for (char const * column : { "avg ms", "peak ms", "calls" }) {
		ImGui::TableSetupColumn(column);
	}
	ImGui::TableHeadersRow();
	return(true);
}


void Draw_Probe_Table(char const * id, char const * title, PerfProbe first, PerfProbe last)
{
	if (!Begin_Probe_Table(id, title)) {
		return;
	}
	for (int probe = first; probe <= last; probe++) {
		PerfProbeStat const & stat = _Snapshot.Probes[probe];
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		ImGui::TextUnformatted(_ProbeNames[probe]);
		ImGui::TableNextColumn();
		ImGui::Text("%.3f", stat.AverageMs);
		ImGui::TableNextColumn();
		ImGui::Text("%.3f", stat.PeakMs);
		ImGui::TableNextColumn();
		ImGui::Text("%.0f", stat.Calls);
	}
	ImGui::EndTable();
}


// The logic phase also covers command processing, which no part below counts.
void Draw_Logic_Total(void)
{
	float parts = 0.0f;
	for (int probe = PERF_PROBE_TRIGGERS; probe <= PERF_PROBE_HOUSES; probe++) {
		parts += _Snapshot.Probes[probe].AverageMs;
	}
	float const total = _Snapshot.Average.PhaseMs[PERF_LOGIC];
	ImGui::Text("Logic %.2f ms per frame (commands and the rest %.2f)", total, std::max(total - parts, 0.0f));
}


void Draw_World(void)
{
	ImGui::Text("Logic objects %d   units %d   infantry %d", Logic.Count(), Units.Count(), Infantry.Count());
	ImGui::Text("Buildings %d   aircraft %d   anims %d   bullets %d", Buildings.Count(), Aircraft.Count(), Anims.Count(), Bullets.Count());
	ImGui::Text("Game frame %d", Frame);
}


void Draw_Simulation_Page(void)
{
	Draw_Logic_Total();
	Draw_Probe_Table("parts", "Logic tick", PERF_PROBE_TRIGGERS, PERF_PROBE_HOUSES);
	Draw_Probe_Table("kinds", "Object AI by kind", PERF_PROBE_UNITS, PERF_PROBE_OTHER_OBJECTS);
	Draw_Probe_Table("searches", "Searches", PERF_PROBE_PATHFINDING, PERF_PROBE_TARGETING);
	Draw_World();
}


//----------------------------------------------------------------------------
// Memory page
//----------------------------------------------------------------------------

void Draw_Process_Memory(void)
{
	ImGui::Text("Process: %.0f MB in RAM (peak %.0f), %.0f MB private", _Snapshot.WorkingSetMb, _Snapshot.PeakWorkingSetMb, _Snapshot.PrivateMb);

	float const held = To_Mb(_Snapshot.PoolHeldBytes);
	float const used = To_Mb(_Snapshot.PoolUsedBytes);
	ImGui::Text("Object pools: %.2f of %.2f MB in use, %d pools", used, held, (int)_Snapshot.Pools.size());
	ImGui::ProgressBar(held > 0.0f ? used / held : 0.0f, ImVec2(ImGui::GetFontSize() * 20.0f, 0.0f));
}


void Draw_Pool_Row(PoolRow const & pool)
{
	ImGui::TableNextRow();
	ImGui::TableNextColumn();
	ImGui::TextUnformatted(pool.Name);
	for (int value : { pool.Used, pool.Peak, pool.Capacity }) {
		ImGui::TableNextColumn();
		ImGui::Text("%d", value);
	}
	ImGui::TableNextColumn();
	ImGui::Text("%zu", pool.BlockSize);
	ImGui::TableNextColumn();
	ImGui::Text("%.0f", (float)pool.Held_Bytes() / 1024.0f);
}


void Draw_Pool_Table(void)
{
	if (!ImGui::BeginTable("pools", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
		return;
	}
	for (char const * column : { "Pool", "used", "peak", "slots", "bytes each", "KB held" }) {
		ImGui::TableSetupColumn(column);
	}
	ImGui::TableHeadersRow();

	int const rows = std::min((int)_Snapshot.Pools.size(), POOL_ROWS);
	for (int i = 0; i < rows; i++) {
		Draw_Pool_Row(_Snapshot.Pools[i]);
	}
	ImGui::EndTable();
}


void Draw_Memory_Page(void)
{
	Draw_Process_Memory();
	Draw_Pool_Table();
	ImGui::TextDisabled("Largest %d pools. Totals cover all of them.", POOL_ROWS);
}


//----------------------------------------------------------------------------
// Pages
//----------------------------------------------------------------------------

void Draw_Frame_Page(void)
{
	Draw_Rate_Table();
	Draw_Graph();
	ImGui::Separator();
	Draw_Phases();
	ImGui::Separator();
	Draw_Spikes();
}


void Draw_Page(void)
{
	if (_Mode == PERF_OVERLAY_COMPACT) {
		return;
	}
	ImGui::Separator();
	if (_Mode == PERF_OVERLAY_FRAME) {
		Draw_Frame_Page();
	} else if (_Mode == PERF_OVERLAY_SIMULATION) {
		Draw_Simulation_Page();
	} else {
		Draw_Memory_Page();
	}
}

//----------------------------------------------------------------------------
// Placement
//----------------------------------------------------------------------------

// Anchors to the game view, so that the sidebar stays clear.
void Place_Window(void)
{
	constexpr float MARGIN = 8.0f;
	ImVec2 const display = ImGui::GetIO().DisplaySize;

	// The overlay is in window pixels and the view rectangle is in game pixels.
	float left = 0.0f;
	float top = 0.0f;
	float right = display.x;
	float bottom = display.y;
	if (VisibleRect.Width > 0 && VisibleRect.Height > 0 && TacticalRect.Width > 0 && TacticalRect.Height > 0) {
		float const across = display.x / (float)VisibleRect.Width;
		float const down = display.y / (float)VisibleRect.Height;
		left = (float)TacticalRect.X * across;
		top = (float)TacticalRect.Y * down;
		right = (float)(TacticalRect.X + TacticalRect.Width) * across;
		bottom = (float)(TacticalRect.Y + TacticalRect.Height) * down;
	}

	bool const at_right = _Corner != CORNER_BOTTOM_LEFT;
	bool const at_bottom = _Corner != CORNER_TOP_RIGHT;
	ImVec2 const position(at_right ? right - MARGIN : left + MARGIN, at_bottom ? bottom - MARGIN : top + MARGIN);
	ImVec2 const pivot(at_right ? 1.0f : 0.0f, at_bottom ? 1.0f : 0.0f);
	ImGui::SetNextWindowPos(position, ImGuiCond_Always, pivot);
}

}	// namespace


//----------------------------------------------------------------------------
// Public
//----------------------------------------------------------------------------

void Perf_Overlay_Cycle(void)
{
	_Mode = (PerfOverlayMode)((_Mode + 1) % PERF_OVERLAY_COUNT);
	_LastRefresh = 0;
}


void Perf_Overlay_Move(void)
{
	_Corner = (OverlayCorner)((_Corner + 1) % CORNER_COUNT);
}


void Perf_Overlay_Hide(void) { _Mode = PERF_OVERLAY_OFF; }
bool Perf_Overlay_Shown(void) { return(_Mode != PERF_OVERLAY_OFF); }


bool Perf_Overlay_Redraw_Due(void)
{
	if (!Perf_Overlay_Shown()) {
		return(false);
	}
	unsigned int const now = timeGetTime();
	if (now - _LastRedraw < REFRESH_MS) {
		return(false);
	}
	_LastRedraw = now;
	return(true);
}


void Perf_Overlay_Draw(void)
{
	if (!Perf_Overlay_Shown()) {
		return;
	}
	Refresh_Snapshot();

	Place_Window();
	ImGui::SetNextWindowBgAlpha(0.7f);

	ImGuiWindowFlags const flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize
		| ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;

	if (ImGui::Begin("Performance", nullptr, flags)) {
		Draw_Headline();
		Draw_Page();
	}
	ImGui::End();
}
