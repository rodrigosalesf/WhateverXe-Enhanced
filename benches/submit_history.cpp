// Submission history: one 512-byte receipt is appended at each native
// submission boundary, so append() sits on the GPU submission path.
#include "kern_tgl_submit_history.hpp"
#include <benchmark/benchmark.h>
#include <memory>

using namespace TGLSubmitHistory;

namespace {
Record sampleRecord() {
	Record r {};
	for (unsigned i = 0; i < 16; ++i) r.q[i] = 0x1000 + i;
	for (unsigned s = 0; s < 4; ++s)
		for (unsigned f = 0; f < 10; ++f) r.slots[s][f] = (uint64_t(s) << 32) | f;
	for (unsigned i = 0; i < 16; ++i) r.registers[i] = Registers[i];
	return r;
}
}

// Steady state after the early window is full: one ring-slot write per call.
static void BM_submit_history_append(benchmark::State &state) {
	auto history = std::make_unique<History<>>();
	auto record = sampleRecord();
	for (unsigned i = 0; i < 64; ++i) history->append(record);
	for (auto _ : state) {
		++record.q[3];
		history->append(record);
		benchmark::ClobberMemory();
	}
	benchmark::DoNotOptimize(history->attempts);
}
BENCHMARK(BM_submit_history_append);

// Diagnostic snapshot of the whole recent ring.
static void BM_submit_history_copy_ring(benchmark::State &state) {
	auto history = std::make_unique<History<>>();
	const auto record = sampleRecord();
	for (unsigned i = 0; i < 256; ++i) history->append(record);
	auto out = std::make_unique<Record[]>(256);
	for (auto _ : state) {
		uint64_t sequences = 0;
		for (unsigned i = 0; i < 256; ++i)
			sequences += History<>::copy(history->recent[i], out[i]);
		benchmark::DoNotOptimize(sequences);
		benchmark::ClobberMemory();
	}
}
BENCHMARK(BM_submit_history_copy_ring);
