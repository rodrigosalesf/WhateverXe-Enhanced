// Display13 watermark planning: computed for every mode set and every
// latency query (six levels plus transition and SAGV levels per plane).
#include "kern_display13_wm.hpp"
#include <benchmark/benchmark.h>

using namespace Display13WM;

namespace {
struct Mode { uint32_t width, height, htotal; uint64_t pixelHz; uint32_t allocation; bool yTiled; };

// Common panel and external modes: 1080p60 linear (GOP handoff), 1440p60
// and 4K60 Y-tiled (native primary).
constexpr Mode Modes[] {
	{1920, 1080, 2200, 148500000, 2008, false},
	{1920, 1080, 2200, 148500000, 642, true},
	{2560, 1440, 2720, 241500000, 1024, true},
	{3840, 2160, 4400, 594000000, 2048, true},
};

// PCODE latency reply used by Linux's gen12 DRAM tables.
Latency fixtureLatency() { return decodeLatency(0x63503300, 0x00909090, 30); }
}

static void BM_wm_plan(benchmark::State &state) {
	const auto &mode = Modes[state.range(0)];
	const auto latency = fixtureLatency();
	for (auto _ : state) {
		auto width = mode.width;
		benchmark::DoNotOptimize(width);
		auto p = plan(width, mode.htotal, mode.pixelHz, mode.allocation, latency, true,
		                    mode.yTiled, mode.height);
		benchmark::DoNotOptimize(p);
	}
	if (plan(mode.width, mode.htotal, mode.pixelHz, mode.allocation, latency, true, mode.yTiled,
	         mode.height).status != Status::Complete)
		state.SkipWithError("watermark plan is not complete");
}
BENCHMARK(BM_wm_plan)
	->Arg(0)->Arg(1)->Arg(2)->Arg(3)
	->ArgName("mode");

static void BM_wm_decode_latency(benchmark::State &state) {
	uint32_t first = 0x63503300, second = 0x00909090;
	for (auto _ : state) {
		benchmark::DoNotOptimize(first);
		benchmark::DoNotOptimize(second);
		auto latency = decodeLatency(first, second, 30);
		benchmark::DoNotOptimize(latency);
	}
}
BENCHMARK(BM_wm_decode_latency);
