// CPU-only timings: no GPU, MMIO or native driver claims.
#include <benchmark/benchmark.h>
#include <array>
#include "kern_tgl_csb.hpp"
#include "kern_xelp_flight_recorder.hpp"

static void BM_CSBClassify(benchmark::State& state) {
    constexpr std::array<uint64_t,4> inputs{{0x0004000000040000ULL,0x0003000403FF8004ULL,0x0003000400038004ULL,UINT64_MAX}};
    size_t i=0;
    for (auto _ : state) {
        auto raw=inputs[i++%inputs.size()];
        benchmark::DoNotOptimize(raw);
        auto event=TGLCSB::classify(raw);
        benchmark::DoNotOptimize(event);
    }
}
BENCHMARK(BM_CSBClassify);
static void BM_FlightRecorder(benchmark::State& state) {
    XELPFlightRecorder::Recorder<64> recorder;
    recorder.reset(true);
    uint64_t tick=0;
    for (auto _ : state) {
        auto ok=recorder.record(XELPFlightRecorder::Kind::Framebuffer,++tick);
        benchmark::DoNotOptimize(ok);
        benchmark::ClobberMemory();
    }
}
BENCHMARK(BM_FlightRecorder);
BENCHMARK_MAIN();
