// CPU-only timings: no GPU, MMIO or native driver claims.
#include <benchmark/benchmark.h>
#include <array>
#include "kern_tgl_csb.hpp"
#include "kern_xelp_flight_recorder.hpp"
#include "kern_tgl_csb_recent.hpp"
#include "kern_e6_rps.hpp"
#include "kern_xelp_queue_memory.hpp"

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
static void BM_RecentCSB(benchmark::State& state) {
    TGLCSBRecent::History<64> history;
    TGLCSBRecent::Receipt input{};
    for(auto _ : state) {
        ++input.raw;
        auto ok=history.append(input);
        benchmark::DoNotOptimize(ok);
        benchmark::ClobberMemory();
    }
}
BENCHMARK(BM_RecentCSB);
static void BM_RPSV3(benchmark::State& state) {
    uint32_t requested=3;
    for(auto _ : state) {
        requested=requested==20?3:requested+1;
        benchmark::DoNotOptimize(requested);
        auto value=E6RPS::encodeWithRecommendation(requested,4,0x020618U,true,[]{return 0x1200U;},true);
        benchmark::DoNotOptimize(value);
    }
}
BENCHMARK(BM_RPSV3);
static void BM_QueueSurfaceDecode(benchmark::State& state) {
    // Same four surface descriptors as the existing queue-memory test.
    std::array<uint32_t,64> words{};
    const uint32_t bases[4]{0x43393000,0x44514000,0x44514000,0x43C53100};
    for(unsigned i=0;i<4;++i) {
        auto* row=words.data()+i*16;
        row[0]=(i==0||i==3)?0x20094000U:0x20097000U;
        row[1]=(i==0||i==2)?0xCA000000U:0x8A000000U;
        row[2]=0x03FF01FFU;row[3]=0x1FFFU;row[7]=0x09770000U;row[8]=bases[i];
    }
    uint64_t output[4]{};
    auto* bytes=reinterpret_cast<const uint8_t*>(words.data());
    if(!XELPQueueMemory::surfaces(bytes,sizeof(words),output)) {
        state.SkipWithError("invalid benchmark fixture");return;
    }
    for(auto _ : state) {
        benchmark::DoNotOptimize(bytes);
        auto ok=XELPQueueMemory::surfaces(bytes,sizeof(words),output);
        benchmark::DoNotOptimize(ok);
        benchmark::ClobberMemory();
    }
}
BENCHMARK(BM_QueueSurfaceDecode);
BENCHMARK_MAIN();
