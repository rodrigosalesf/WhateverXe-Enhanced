// Display13 framebuffer interrupt collection: runs under the native IRQ lock
// on every display interrupt (vblank, flip done, hotplug).
#include "kern_display13_fb_irq.hpp"
#include <benchmark/benchmark.h>

using namespace Display13FBIRQ;

namespace {
// Fixed register file for the registers collect() can touch. Interrupt
// identity registers are write-1-to-clear, as on hardware.
struct RegisterIO {
	enum Slot : unsigned {
		MasterReg, DriverReg,
		IIR0, IER0, IMR0, IIR1, IER1, IMR1, IIR2, IER2, IMR2,
		SDEIIR, SDEIER, SDEIMR, DDIReg, TCReg, HPDIIR, HPDIER, HPDIMR, NorthReg,
		Other, SlotCount
	};
	uint32_t r[SlotCount] {};
	static unsigned slot(uint32_t reg) {
		switch (reg) {
			case Master: return MasterReg;
			case Driver: return DriverReg;
			case PipeIIR(0): return IIR0;
			case PipeIIR(0) + 4: return IER0;
			case PipeIIR(0) - 4: return IMR0;
			case PipeIIR(1): return IIR1;
			case PipeIIR(1) + 4: return IER1;
			case PipeIIR(1) - 4: return IMR1;
			case PipeIIR(2): return IIR2;
			case PipeIIR(2) + 4: return IER2;
			case PipeIIR(2) - 4: return IMR2;
			case 0xC4008: return SDEIIR;
			case 0xC400C: return SDEIER;
			case 0xC4004: return SDEIMR;
			case DDIControl: return DDIReg;
			case TCControl: return TCReg;
			case HPDBank: return HPDIIR;
			case HPDBank + 4: return HPDIER;
			case HPDBank - 4: return HPDIMR;
			case NorthControl: return NorthReg;
			default: return Other;
		}
	}
	static bool w1c(unsigned s) {
		return s == IIR0 || s == IIR1 || s == IIR2 || s == SDEIIR || s == HPDIIR;
	}
	bool readable(uint32_t) const { return true; }
	uint32_t read(uint32_t reg) const { return r[slot(reg)]; }
	void write(uint32_t reg, uint32_t value) {
		const auto s = slot(reg);
		r[s] = w1c(s) ? r[s] & ~value : value;
	}
};

// All three pipes powered (PG1/PG2 plus pipe wells A..C).
constexpr uint32_t AllPipeWells = 3U | (1U << 2) | (1U << 10) | (1U << 12) | (1U << 14);

State enabledState() {
	State s;
	s.begun = s.enabled = true;
	s.active = 7;
	s.ports = 3;
	return s;
}

RegisterIO armedIO() {
	RegisterIO io;
	io.r[RegisterIO::DriverReg] = AllPipeWells;
	for (unsigned p = 0; p < 3; ++p) {
		io.r[RegisterIO::IER0 + 3 * p] = PipeOwned;
		io.r[RegisterIO::IMR0 + 3 * p] = ~PipeOwned;
	}
	io.r[RegisterIO::SDEIER] = 3U << 16;
	io.r[RegisterIO::SDEIMR] = ~(3U << 16);
	return io;
}
}

// Steady state: one pipe signals vblank and flip done.
static void BM_fb_irq_collect_vblank(benchmark::State &state) {
	auto io = armedIO();
	auto s = enabledState();
	for (auto _ : state) {
		io.r[RegisterIO::MasterReg] = Enable | (1U << 16);
		io.r[RegisterIO::IIR0] = 1U | 8U;
		auto events = collect(io, s);
		benchmark::DoNotOptimize(events);
		benchmark::ClobberMemory();
	}
	if (s.faulted)
		state.SkipWithError("collect faulted");
}
BENCHMARK(BM_fb_irq_collect_vblank);

// Busy case: three pipes with vblank/flip and a PCH hotplug on DDI A.
static void BM_fb_irq_collect_three_pipes_hotplug(benchmark::State &state) {
	auto io = armedIO();
	auto s = enabledState();
	for (auto _ : state) {
		io.r[RegisterIO::MasterReg] = Enable | (7U << 16) | (1U << 23);
		io.r[RegisterIO::IIR0] = 1U | 8U;
		io.r[RegisterIO::IIR1] = 1U | 8U;
		io.r[RegisterIO::IIR2] = 1U;
		io.r[RegisterIO::SDEIIR] = 1U << 16;
		io.r[RegisterIO::DDIReg] = 2U;
		auto events = collect(io, s);
		benchmark::DoNotOptimize(events);
		benchmark::ClobberMemory();
	}
	if (s.faulted)
		state.SkipWithError("collect faulted");
}
BENCHMARK(BM_fb_irq_collect_three_pipes_hotplug);
