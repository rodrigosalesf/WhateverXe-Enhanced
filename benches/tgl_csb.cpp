// Tiger Lake context-status-buffer intake: runs on every engine context
// switch interrupt, so its per-event cost is paid at GPU submission rate.
#include "kern_tgl_csb.hpp"
#include <benchmark/benchmark.h>
#include <array>
#include <vector>

using namespace TGLCSB;

namespace {
constexpr unsigned Idle = 0x7FF;

uint64_t rawEvent(unsigned away, unsigned to, bool newQueue, unsigned detail,
                  unsigned awayCounter = 0, unsigned toCounter = 0, bool semaphore = false) {
	return (static_cast<uint64_t>(away << 15 | awayCounter << 26 | detail) << 32) |
		(to << 15 | toCounter << 26 | (semaphore ? 4U : 0U) | (newQueue ? 1U : 0U));
}

// A steady submission pattern that touches every handler class: idle to
// active, lite restore, element switch, semaphore wait, preemption and idle.
std::vector<uint64_t> eventStream(size_t count) {
	std::vector<uint64_t> events;
	events.reserve(count);
	unsigned id = 1, counter = 0;
	while (events.size() < count) {
		const unsigned next = id % 0x7FE + 1, nextCounter = (counter + 1) & 63;
		events.push_back(rawEvent(Idle, id, true, 0, 0, counter));
		events.push_back(rawEvent(id, id, true, 0, counter, counter));
		events.push_back(rawEvent(id, next, false, 0, counter, nextCounter));
		events.push_back(rawEvent(next, Idle, false, 4, nextCounter, 0, true));
		events.push_back(rawEvent(Idle, next, true, 0, 0, nextCounter));
		events.push_back(rawEvent(next, id, true, 5, nextCounter, counter));
		events.push_back(rawEvent(id, Idle, true, 3, counter, 0));
		events.push_back(rawEvent(Idle, Idle, true, 0));
		events.push_back(rawEvent(id, Idle, false, 0, counter, 0));
		id = next;
		counter = nextCounter;
	}
	events.resize(count);
	return events;
}

// Hardware status page model: entries are plain memory, MMIO is never needed.
struct RingIO {
	std::array<uint64_t, Capacity> slots {};
	std::array<uint64_t, 16> mmio {};
	uint32_t tail {ResetIndex};
	uint64_t clock {};
	bool resetPointers(uint32_t n) { return n == ResetIndex; }
	void writeTail(uint32_t n) { tail = n; }
	void flushEntriesAndTail() {}
	uint32_t readTail() { return tail; }
	void readFence() {}
	uint64_t nowNs() { return clock; }
	void delayUs(unsigned n) { clock += n * 1000ULL; }
	uint64_t readEntry(uint32_t i) { return slots[i]; }
	void writeEntry(uint32_t i, uint64_t n) { slots[i] = n; }
	uint64_t readMMIO64(uint32_t offset) { return mmio[offset / 8 % 16]; }
};

struct Dispatch {
	uint64_t flags {}, identities {}, handlers {};
	bool operator()(const Sample &sample) {
		const auto event = classify(sample.raw);
		const auto legacy = legacyEntry(event);
		flags += legacy.flags;
		identities ^= legacy.identity;
		handlers += static_cast<unsigned>(handlerFor(event));
		return event.kind != Kind::Invalid;
	}
};
}

static void BM_csb_classify_dispatch(benchmark::State &state) {
	const auto events = eventStream(static_cast<size_t>(state.range(0)));
	for (auto _ : state) {
		Dispatch dispatch;
		for (const auto raw : events) {
			Sample sample;
			sample.raw = raw;
			dispatch(sample);
		}
		benchmark::DoNotOptimize(dispatch);
	}
	state.SetItemsProcessed(state.iterations() * state.range(0));
}
BENCHMARK(BM_csb_classify_dispatch)->Arg(64)->Arg(1024);

// One interrupt draining a full ring of eleven events through the
// production read/poison/advance loop.
static void BM_csb_drain_full_ring(benchmark::State &state) {
	const auto events = eventStream(Capacity * 64);
	RingIO io;
	State csb;
	if (!initialize(csb, io)) {
		state.SkipWithError("CSB initialization failed");
		return;
	}
	size_t cursor = 0;
	for (auto _ : state) {
		uint32_t index = csb.head;
		for (uint32_t n = 0; n < Capacity - 1; ++n) {
			index = index + 1 == Capacity ? 0 : index + 1;
			io.slots[index] = events[cursor++ % events.size()];
		}
		io.tail = index;
		Dispatch dispatch;
		const auto error = drain(csb, io, dispatch);
		if (error != Error::None) {
			state.SkipWithError("CSB drain rejected the event stream");
			break;
		}
		benchmark::DoNotOptimize(dispatch);
		benchmark::ClobberMemory();
	}
}
BENCHMARK(BM_csb_drain_full_ring);
