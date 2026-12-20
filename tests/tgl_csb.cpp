// CPU-only tests: clang++ -std=c++14 -fsanitize=address,undefined tests/tgl_csb.cpp
#include "../WhateverXe/kern_tgl_csb.hpp"
#include "../WhateverXe/kern_tgl_csb_recent.hpp"
#include <array>
#include "test_check.hpp"
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <vector>

using namespace TGLCSB;

struct IO {
	std::array<uint64_t, Capacity> slots {};
	std::array<uint64_t, 16> mmio {};
	uint32_t tail {ResetIndex}, tailReads {}, entryReads {}, mmioReads {}, writes {}, delays {};
	uint64_t clock {}, publishAt {UINT64_MAX}, publishValue {0x123456789abcdef0ULL};
	uint32_t publishIndex {};
	bool fenced {}, advanceClock {true}, publishOnMMIO {};
	std::vector<unsigned> resetOrder;
	unsigned failPointerAt {}, pointerCalls {};
	std::function<void()> resetHook;
	bool resetPointers(uint32_t n) { TEST_REQUIRE(n == 11); resetOrder.push_back(1); ++pointerCalls; if(resetHook)resetHook(); return pointerCalls != failPointerAt; }
	void writeTail(uint32_t n) { tail = n; resetOrder.push_back(2); if(resetHook)resetHook(); }
	void flushEntriesAndTail() { resetOrder.push_back(3); if(resetHook)resetHook(); }
	uint32_t readTail() { ++tailReads; fenced = false; return tail; }
	void readFence() { fenced = true; }
	uint64_t nowNs() { return clock; }
	void delayUs(unsigned n) {
		TEST_REQUIRE(n == 1); ++delays;
		if (advanceClock) clock += 1000;
		if (clock >= publishAt) slots[publishIndex] = publishValue;
	}
	uint64_t readEntry(uint32_t i) { TEST_REQUIRE(fenced); ++entryReads; return slots.at(i); }
	void writeEntry(uint32_t i, uint64_t n) { slots.at(i) = n; ++writes; if(resetHook)resetHook(); }
	uint64_t readMMIO64(uint32_t offset) {
		TEST_REQUIRE(fenced && offset % 8 == 0); ++mmioReads;
		if (publishOnMMIO) slots.at(publishIndex) = publishValue;
		return mmio.at(offset / 8);
	}
};

struct Consumer {
	IO &io;
	explicit Consumer(IO &source) : io(source) {}
	std::vector<Sample> samples;
	unsigned rejectAt {99};
	bool operator()(const Sample &sample) {
		TEST_REQUIRE(io.slots.at(sample.index) == Sentinel);
		samples.push_back(sample);
		return samples.size() != rejectAt;
	}
};

// Compare all fields, not padding or the object representation.
static bool sameState(const State &a, const State &b) {
	return a.head==b.head && a.error==b.error &&
		a.draining==b.draining && a.initializing==b.initializing;
}

// Preserve the observed counter and show actual/expected on failure.
static bool countIs(const char *what, unsigned actual, unsigned expected) {
	if (actual != expected)
		std::fprintf(stderr, "count mismatch: %s actual=%u expected=%u\n", what, actual, expected);
	return actual == expected;
}

static void fresh(State &state, IO &io) {
	TEST_REQUIRE(initialize(state, io));
	TEST_REQUIRE(state.head == 11 && state.error == Error::None && io.tail == 11);
	TEST_REQUIRE((io.resetOrder == std::vector<unsigned>{1, 2, 3, 1}));
	for (auto v : io.slots) TEST_REQUIRE(v == Sentinel);
	io.writes = 0;
}

static void resetFailureTests() {
    // An inaccessible posted read must not publish a new software head.
    for (unsigned failAt : {1U,2U}) {
        State state; IO io; state.head=5; state.error=Error::Rejected;
        io.tail=5; io.slots.fill(42); io.failPointerAt=failAt;
        TEST_REQUIRE(!initialize(state,io));
        TEST_REQUIRE(state.error==Error::Unavailable && state.head==5 && !state.draining);
        TEST_REQUIRE(io.pointerCalls==failAt);
        TEST_REQUIRE(io.writes==(failAt==1?0U:Capacity));
        TEST_REQUIRE(io.tail==(failAt==1?5U:ResetIndex));
        for(auto slot:io.slots)TEST_REQUIRE(slot==(failAt==1?42U:Sentinel));
        Consumer consumer{io};
        TEST_REQUIRE(drain(state,io,consumer)==Error::Unavailable && io.tailReads==0);
        io.failPointerAt=0;io.resetOrder.clear();fresh(state,io);
    }
}

static void nestedInitializationTests() {
    // Two pointer writes, tail, twelve entries and flush. A nested reset
    // must never proceed and the outer call must stop at the injected phase.
    for(unsigned phase=1;phase<=16;++phase) {
        State state;IO io;state.head=5;state.error=Error::Rejected;
        unsigned calls=0;
        io.resetHook=[&] {
            if(++calls!=phase)return;
            // Disable callback recursion so the old implementation fails
            // the assertion rather than exhausting the stack.
            const auto before=io.writes;
            const auto order=io.resetOrder.size();
            const auto pointerCalls=io.pointerCalls;
            TEST_REQUIRE(!initialize(state,io));
            TEST_REQUIRE(io.writes==before && io.resetOrder.size()==order &&
                   io.pointerCalls==pointerCalls);
        };
        TEST_REQUIRE(!initialize(state,io));
        TEST_REQUIRE(calls==phase && state.head==5 && state.error==Error::Unavailable &&
               !state.draining && !state.initializing);
        Consumer consumer{io};
        TEST_REQUIRE(drain(state,io,consumer)==Error::Unavailable && io.tailReads==0);
        io.resetHook=nullptr;io.resetOrder.clear();fresh(state,io);
    }
}

static void drainDuringInitializationTests() {
    // Each of the sixteen native reset/CPU publication boundaries.
    for (unsigned phase=1; phase<=16; ++phase) {
        State state; IO io; state.head=5;
        unsigned calls=0, admissions=0, dispatches=0;
        auto admit=[&](const Sample &) { ++admissions; return true; };
        auto consume=[&](const Sample &) { ++dispatches; return true; };
        io.resetHook=[&] {
            if (++calls!=phase) return;
            TEST_REQUIRE(drain(state,io,admit,consume)==Error::Unavailable);
            TEST_REQUIRE(!initialize(state,io));
        };
        TEST_REQUIRE(!initialize(state,io));
        TEST_REQUIRE(calls==phase && state.head==5 && !state.initializing);
        TEST_REQUIRE(state.error==Error::Unavailable && !state.draining);
        TEST_REQUIRE(!io.tailReads && !io.entryReads && !io.mmioReads);
        TEST_REQUIRE(!admissions && !dispatches);
        TEST_REQUIRE(drain(state,io,admit,consume)==Error::Unavailable);
        io.resetHook=nullptr;io.resetOrder.clear();fresh(state,io);
    }
    // An overlapping call must not replace a previously latched failure.
    for (auto error : {Error::Rejected,Error::ConflictingSample,Error::ResetDuringDrain}) {
        State state;IO io;state.initializing=true;state.error=error;
        Consumer consume{io};
        TEST_REQUIRE(!initialize(state,io) && state.error==error);
        TEST_REQUIRE(drain(state,io,consume)==error);
        TEST_REQUIRE(!io.tailReads && !io.pointerCalls && !io.writes);
        TEST_REQUIRE(consume.samples.empty());
    }
}

static void eventTests() {
	const unsigned idle = 0x7FF;
	auto check = [](unsigned away, unsigned to, bool newQueue, unsigned detail,
	                Kind expected, unsigned awayCounter = 0, unsigned toCounter = 0) {
		TEST_REQUIRE(away <= 0x7FFU && to <= 0x7FFU);
		TEST_REQUIRE(awayCounter <= 63U && toCounter <= 63U && detail <= 15U);
		const uint64_t raw = (uint64_t{away} << 47) | (uint64_t{awayCounter} << 58)
			| (uint64_t{detail} << 32) | (uint64_t{to} << 15)
			| (uint64_t{toCounter} << 26) | uint64_t{newQueue};
		const auto event = classify(raw);
		TEST_REQUIRE(event.raw == raw && event.kind == expected);
		TEST_REQUIRE(event.away.id == away && event.to.id == to);
		TEST_REQUIRE(event.away.counter == awayCounter && event.to.counter == toCounter);
		TEST_REQUIRE(event.detail == detail && event.newQueue == newQueue);
	};
	check(idle, 0xAB, true, 0, Kind::IdleToActive); // PRM1
	for (unsigned detail = 0; detail <= 5; ++detail)
		check(0xAB, idle, true, detail, Kind::PreemptToIdle); // PRM2
	for (unsigned detail = 0; detail <= 15; ++detail) {
		check(idle, idle, true, detail, Kind::IdlePreempt); // PRM3 detail X
		check(0xAB, 0xAB, true, detail, Kind::LiteRestore); // PRM7 detail N/A
	}
	check(0xAB, 0x7BC, true, 0, Kind::NewQueueComplete); // PRM4
	check(0xAB, 0x7BC, true, 5, Kind::NewQueuePreempt); // PRM5
	for (unsigned detail = 1; detail <= 4; ++detail) {
		check(0xAB, 0x7BC, true, detail, Kind::NewQueueWait); // PRM6
		check(0xAB, 0x7AC, false, detail, Kind::ElementWait); // PRM9
		check(0xAB, idle, false, detail, Kind::ActiveToIdleWait); // PRM10
	}
	// Captured r117 RCS event: ID6 -> idle, signal semaphore wait, NOT complete.
	const auto semaphore = classify(0x0003000403FF8004ULL);
	TEST_REQUIRE(nativeSemaphoreWait(semaphore));
	TEST_REQUIRE(handlerFor(semaphore) == Handler::ActiveToIdle);
	TEST_REQUIRE(legacyEntry(semaphore).flags == 0x888);
	TEST_REQUIRE(legacyEntry(semaphore).identity == 0xC0);
	TEST_REQUIRE(handlerFor(classify(0x0003000400038004ULL)) == Handler::ElementSwitch);
	for (unsigned detail = 1; detail <= 5; ++detail) {
		const auto raw = (static_cast<uint64_t>(0x30000 | detail) << 32) | 0x03FF8004;
		TEST_REQUIRE(handlerFor(classify(raw)) == (detail == 4
			? Handler::ActiveToIdle : Handler::IncompleteToIdle));
	}
	check(0xAB, 0x7AC, false, 0, Kind::ElementComplete); // PRM8
	check(0xAB, idle, false, 0, Kind::ActiveToIdleComplete); // PRM10
	check(0xAB, idle, false, 5, Kind::ActiveToIdlePreempt); // PRM10 footnote
	// Same context ID with distinct submission counters is not lite restore.
	check(2, 2, true, 0, Kind::NewQueueComplete, 0, 1);
	check(2, 2, false, 0, Kind::ElementComplete, 0, 1);
	check(2, 2, true, 0, Kind::NewQueueComplete, 63, 0);
	check(0x7FE, 0x7FE, true, 15, Kind::LiteRestore, 63, 63);
	check(0x7FE, 0x7FF, true, 5, Kind::PreemptToIdle, 63, 63);
	// Captured r82 event3: keep an explicit invalid classification. No bypass.
	TEST_REQUIRE(classify(0x0001000000010000ULL).kind == Kind::Invalid);
	for (unsigned detail = 6; detail <= 15; ++detail) {
		check(1, 2, false, detail, Kind::Invalid);
		check(1, idle, true, detail, Kind::Invalid);
	}
	check(idle, 1, false, 0, Kind::Invalid);
	check(1, 2, false, 5, Kind::Invalid);
	TEST_REQUIRE(classify(Sentinel).kind == Kind::Invalid);
	// Payload metadata survives classification, even when a handler ignores it.
	const auto metadata = classify((0xABCDEF04ULL << 32) | 0xFC015BFCULL);
	TEST_REQUIRE(metadata.engineClass == 7 && metadata.engineInstance == 47);
	TEST_REQUIRE(metadata.semaphoreWaitMode && metadata.waitDetail == 120);
}

#include "../WhateverXe/kern_display13_power_bridge.hpp"
#include "display_power_io.hpp"

// Drop and reacquire the output lease without a GT reset. The fake HWSP
// publishes an entry only after several empty polls with the display off.
static void displayIdleCycles() {
    PowerIO device;
    Display13Power::NativeBridge bridge;
    using Display13Power::Status;
    TEST_REQUIRE(bridge.begin(device, 0, 1).status == Status::Complete);
    TEST_REQUIRE(bridge.adoptBootPath(1, 0, 0).status == Status::Complete);
    State state;
    IO io;
    fresh(state, io);
    Consumer consumer(io);
    for (unsigned cycle = 0; cycle < 4096; ++cycle) {
        TEST_REQUIRE(bridge.outputHeld(device, 0, 0));
        TEST_REQUIRE(submissionStillOwned(true, true, 1, 1, state));
        const auto head = state.head;
        TEST_REQUIRE(bridge.putDDI(device, 0).status == Status::Complete);
        TEST_REQUIRE(bridge.putPG(device, 1).status == Status::Complete);
        TEST_REQUIRE(!bridge.outputHeld(device, 0, 0));
        for (unsigned poll = 0; poll < 4; ++poll) {
            TEST_REQUIRE(drain(state, io, consumer) == Error::None);
            TEST_REQUIRE(state.head == head && consumer.samples.empty());
        }
        io.tail = (head + 1) % Capacity;
        io.slots.at(io.tail) = cycle + 1;
        TEST_REQUIRE(bridge.getPG(device, 1).status == Status::Complete);
        TEST_REQUIRE(drain(state, io, consumer) == Error::None);
        TEST_REQUIRE(consumer.samples.size() == 1 && consumer.samples.front().raw == cycle + 1);
        TEST_REQUIRE(bridge.getDDI(device, 0).status == Status::Complete);
        TEST_REQUIRE(drain(state, io, consumer) == Error::None);
        TEST_REQUIRE(consumer.samples.size() == 1 && state.head == io.tail);
        consumer.samples.clear();
    }
    TEST_REQUIRE(bridge.outputHeld(device, 0, 0));
    TEST_REQUIRE(!submissionStillOwned(true, true, 1, 2, state));
}

static void catchupTests() {
    const uint8_t on[] {1, 0, 0, 0};
    const uint8_t off[] {0, 0, 0, 0};
    const uint8_t wrongEndian[] {0, 0, 0, 1};
    TEST_REQUIRE(catchupEnabled(on, sizeof(on)));
    TEST_REQUIRE(!catchupEnabled(off, sizeof(off)) && !catchupEnabled(wrongEndian, sizeof(wrongEndian)));
    TEST_REQUIRE(!catchupEnabled(on, 1) && !catchupEnabled(on, 5) && !catchupEnabled(nullptr, 4));

    for (bool enabled : {false, true}) {
        State state;
        IO io;
        fresh(state, io);
        state.head = 10;
        io.tail = 11;
        io.slots[11] = 11;
        Consumer consumer {io};
        auto admit = [](const Sample &) { return true; };
        auto consume = [&](const Sample &sample) {
            if (sample.index == 11) {
                // The producer wraps and advances while the native handler runs.
                io.slots[0] = 12;
                io.slots[1] = 13;
                io.slots[2] = 14;
                io.tail = 2;
            }
            return consumer(sample);
        };
        uint32_t caughtUp = 99;
        TEST_REQUIRE(drain(state, io, admit, consume, [&] { return enabled; }, caughtUp) == Error::None);
        TEST_REQUIRE(caughtUp == (enabled ? 2u : 0u));
        TEST_REQUIRE(io.tailReads == (enabled ? 2u : 1u) && io.mmioReads == 0 && io.delays == 0);
        TEST_REQUIRE(state.head == (enabled ? 1u : 11u));
        TEST_REQUIRE(io.slots[2] == 14);
        TEST_REQUIRE(drain(state, io, admit, consume) == Error::None);
        TEST_REQUIRE(state.head == 2 && consumer.samples.size() == 4);
        for (size_t i = 0; i < consumer.samples.size(); ++i)
            TEST_REQUIRE(consumer.samples[i].raw == i + 11);
    }

    for (uint32_t secondTail : {1u, Capacity, UINT32_MAX}) {
        State state;
        IO io;
        fresh(state, io);
        io.slots[0] = 3;
        io.tail = 0;
        auto admit = [](const Sample &) { return true; };
        Consumer consumer {io};
        auto consume = [&](const Sample &sample) {
            io.tail = secondTail;
            return consumer(sample);
        };
        uint32_t caughtUp;
        TEST_REQUIRE(drain(state, io, admit, consume, [] { return true; }, caughtUp) == Error::None);
        TEST_REQUIRE(caughtUp == 0 && state.head == 0 && io.tailReads == 2);
        TEST_REQUIRE(io.slots[1] == Sentinel && io.delays == 0 && io.mmioReads == 0);
    }

    for (bool reject : {false, true}) {
        State state;
        IO io;
        fresh(state, io);
        io.tail = 9;
        for (uint32_t i = 0; i <= 9; ++i) io.slots[i] = i + 30;
        auto admit = [&](const Sample &sample) { return !reject || sample.index != 10; };
        Consumer consumer {io};
        auto consume = [&](const Sample &sample) {
            if (sample.index == 9) {
                io.slots[10] = 40;
                io.slots[11] = 41;
                io.tail = 11;
            }
            return consumer(sample);
        };
        uint32_t caughtUp;
        TEST_REQUIRE(drain(state, io, admit, consume, [] { return true; }, caughtUp) ==
                     (reject ? Error::Rejected : Error::None));
        TEST_REQUIRE(state.head == (reject ? 9u : 10u) && caughtUp == (reject ? 0u : 1u));
        TEST_REQUIRE(io.slots[10] == (reject ? 40u : Sentinel) && io.slots[11] == 41u);
        TEST_REQUIRE(io.tailReads == 2 && io.mmioReads == 0 && io.delays == 0);
    }

    {
        State state;
        IO io;
        fresh(state, io);
        io.tail = 0;
        io.slots[0] = 21;
        bool sameOwnerAndMode = true;
        auto admit = [](const Sample &) { return true; };
        Consumer consumer {io};
        auto consume = [&](const Sample &sample) {
            if (sample.index == 0) {
                io.slots[1] = 22;
                io.slots[2] = 23;
                io.tail = 2;
            }
            if (sample.index == 1) sameOwnerAndMode = false;
            return consumer(sample);
        };
        uint32_t caughtUp;
        TEST_REQUIRE(drain(state, io, admit, consume, [&] { return sameOwnerAndMode; }, caughtUp) ==
                     Error::None);
        TEST_REQUIRE(state.head == 1 && caughtUp == 1 && io.entryReads == 2 && io.slots[2] == 23);
        TEST_REQUIRE(drain(state, io, admit, consume) == Error::None);
        TEST_REQUIRE(state.head == 2 && consumer.samples.size() == 3);
    }

    State empty;
    IO io;
    fresh(empty, io);
    auto admit = [](const Sample &) { return true; };
    Consumer consumer {io};
    uint32_t caughtUp = 99;
    TEST_REQUIRE(drain(empty, io, admit, consumer, [] { return true; }, caughtUp) == Error::None);
    TEST_REQUIRE(io.tailReads == 1 && consumer.samples.empty() && caughtUp == 0);
}

int main(int argc, char **argv) {
    static_assert(wakePointerResetWrite(11) == 0xFF0FBB0BU);
    static_assert(pointerResetWrite(11) == 0x0F0F0B0BU);

    displayIdleCycles();
    catchupTests();
    // Direct helper contract: invalid indices never touch the backend.
    for (uint32_t bad : {Capacity, 15U, UINT32_MAX}) {
        IO io;
        const auto sample = readSample(bad, io);
        TEST_REQUIRE(sample.index == bad && sample.raw == Sentinel);
        TEST_REQUIRE(io.entryReads == 0 && io.mmioReads == 0 && io.delays == 0);
    }
    for (uint32_t index = 0; index < Capacity; ++index) {
        IO io;
        io.slots[index] = uint64_t{index} + 1;
        io.readFence();
        const auto sample = readSample(index, io);
        TEST_REQUIRE(sample.index == index && sample.raw == uint64_t{index} + 1);
        TEST_REQUIRE(sample.source == Source::HWSP && sample.retries == 0);
        TEST_REQUIRE(io.entryReads == 1 && io.mmioReads == 0 && io.delays == 0);
        State failed;
        failed.error = Error::Rejected;
        const auto blocked = readSample(index, io, &failed);
        TEST_REQUIRE(blocked.raw == Sentinel && io.entryReads == 1);
    }
	// The external exact-donor audit uses this to compare ABI translation.
	if (argc == 2) {
		const auto event = classify(strtoull(argv[1], nullptr, 16));
		const auto entry = legacyEntry(event);
		printf("%08x:%08x\n", entry.identity, entry.flags);
		return 0;
	}
	resetFailureTests();
	nestedInitializationTests();
	drainDuringInitializationTests();
	eventTests();
	// Recent history wraps, preserves exact admission decisions, separates
	// engine instances and retains generation (no reset-epoch inference).
	{
		TGLCSBRecent::History<> first, second;
		TGLCSBRecent::Receipt r{},out[8]{};
		TEST_REQUIRE(first.snapshot(out,8)==0);
		TEST_REQUIRE(first.snapshot(nullptr,8)==0);
		for(unsigned i=0;i<10000;++i) {
			r.raw=i;r.generation=i/5000;r.admitted=i!=9999;r.head=i%12;
			TEST_REQUIRE(first.append(r));
		}
		TEST_REQUIRE(first.drops()==0 && second.snapshot(out,8)==0);
		TEST_REQUIRE(first.snapshot(out,8)==8);
		for(unsigned i=0;i<8;++i) {
			TEST_REQUIRE(out[i].sequence==10000-i && out[i].raw==9999-i);
			TEST_REQUIRE(out[i].generation==1 && out[i].admitted==(i!=0));
		}
		TGLCSBRecent::Receipt oldest{};
		TEST_REQUIRE(first.newest(63,oldest) && oldest.sequence==9937);
		TEST_REQUIRE(!first.newest(64,oldest) && oldest.sequence==9937);
		TEST_REQUIRE(second.append(r) && second.newest(0,oldest) && oldest.sequence==1);
	}

	// Model masked-register semantics, including r89's observed 0x7007.
	// Only documented read/write fields may change. This does not model GPU
	// ring behavior; the predicted HWSP/MMIO alignment needs a live test.
	for (unsigned old = 0; old <= 0xFFFF; ++old) {
		const auto write = pointerResetWrite(ResetIndex);
		const auto mask = write >> 16;
		const auto after = (old & ~mask) | (write & mask);
		TEST_REQUIRE((after & 0x0F0F) == 0x0B0B);
		TEST_REQUIRE((after & 0xF0F0) == (old & 0xF0F0));
		if (old == 0x7007) TEST_REQUIRE(after == 0x7B0B);
	}
	TEST_REQUIRE(handlerFor(classify(0x0000800503FF8000ULL)) == Handler::IncompleteToIdle);
	TEST_REQUIRE(handlerFor(classify(0x03FF800003FF8001ULL)) == Handler::IdlePreempt);
	TEST_REQUIRE(handlerFor(classify(0x0001000000010000ULL)) == Handler::Invalid);
	for (unsigned detail = 1; detail <= 4; ++detail) {
		TEST_REQUIRE(handlerFor(classify((static_cast<uint64_t>(0x8000 | detail) << 32) | 0x10000))
			== Handler::IncompleteElementSwitch);
	}
	// Feed the historical sequence through intake and classification together.
	// Event3's unexplained same-submission transition must not be skipped or
	// promoted into a made-up lite restore; event4 remains undispatched.
	{
		State state; IO io; fresh(state, io); io.tail = 4;
		const uint64_t sequence[] {0x03FF800000008001ULL, 0x0000800003FF8000ULL,
			0x03FF800000010001ULL, 0x0001000000010000ULL, 0x0001000003FF8000ULL};
		for (unsigned i = 0; i < 5; ++i) io.slots[i] = sequence[i];
		unsigned accepted = 0, rejected = 0;
		auto accept = [&](const Sample &sample) {
			if (classify(sample.raw).kind == Kind::Invalid) { ++rejected; return false; }
			++accepted; return true;
		};
		TEST_REQUIRE(drain(state, io, accept) == Error::Rejected);
		TEST_REQUIRE(accepted == 3 && rejected == 1 && state.head == 3);
		TEST_REQUIRE(io.slots[4] == sequence[4]);
		TEST_REQUIRE(drain(state, io, accept) == Error::Rejected && rejected == 1);
	}
	// E5-Q6 2026-11-28: actual RCS rejection, ID6/counter0 -> same
	// submission with newQueue clear. Do not infer a lite restore or completion.
	{
		const uint64_t raw = 0x0003000000030000ULL;
		const auto event = classify(raw);
		TEST_REQUIRE(event.away.id == 6 && event.to.id == 6);
		TEST_REQUIRE(event.away.counter == 0 && event.to.counter == 0);
		TEST_REQUIRE(!event.newQueue && event.detail == 0);
		TEST_REQUIRE(event.kind == Kind::Invalid && handlerFor(event) == Handler::Invalid);
		State state; IO io; fresh(state, io);
		state.head = 7; io.tail = 8; io.slots[8] = raw;
		io.slots[9] = 0x0003000003FF8000ULL;
		unsigned dispatched = 0, rejected = 0;
		auto accept = [&](const Sample &sample) {
			TEST_REQUIRE(sample.index == 8 && sample.raw == raw);
			if (handlerFor(classify(sample.raw)) == Handler::Invalid) {
				++rejected; return false;
			}
			++dispatched; return true;
		};
		TEST_REQUIRE(drain(state, io, accept) == Error::Rejected);
		TEST_REQUIRE(state.head == 8 && rejected == 1 && dispatched == 0);
		TEST_REQUIRE(io.slots[9] == 0x0003000003FF8000ULL);
		io.tail = 9;
		TEST_REQUIRE(drain(state, io, accept) == Error::Rejected);
		TEST_REQUIRE(rejected == 1 && dispatched == 0);
	}
	// The exact Q6 value can also be presented by indexed MMIO when
	// the HWSP entry is unavailable. Its origin is not proof of validity.
	// A newly arriving tail does not license replay or consume later work.
	{
		State state; IO io; fresh(state, io);
		state.head = 7; io.tail = 8; io.mmio.fill(Sentinel);
		io.mmio[mmioOffset(8)/8] = 0x0003000000030000ULL;
		unsigned calls = 0;
		auto accept = [&](const Sample &sample) {
			++calls;
			TEST_REQUIRE(sample.index == 8 && sample.source == Source::MMIO);
			TEST_REQUIRE(sample.retries == 10 && handlerFor(classify(sample.raw)) == Handler::Invalid);
			io.tail = 9; io.slots[9] = 0x0003000003FF8000ULL;
			return false;
		};
		TEST_REQUIRE(drain(state, io, accept) == Error::Rejected);
		TEST_REQUIRE(state.head == 8 && calls == 1 && io.mmioReads == 1);
		TEST_REQUIRE(drain(state, io, accept) == Error::Rejected);
		TEST_REQUIRE(calls == 1 && io.tailReads == 1);
		TEST_REQUIRE(io.slots[9] == 0x0003000003FF8000ULL);
	}
	// Physical E5/E5.1 incident replay: preserve the rejected slot and
	// head before dispatch, including the semaphore-signal variant.
	{
		struct Incident { uint64_t raw, next; unsigned head, index, tail, id, detail, cls; bool semaphore; };
		const Incident cases[] {
			{0x0003000000030000ULL,0x0003000003FF8000ULL,7,8,8,6,0,0,false},
			{0x019800040198001CULL,0x019800003FF8018ULL,1,2,3,816,4,3,true},
			{0x0002800000028018ULL,0x0002800003FF8018ULL,0,1,2,5,0,3,false},
			{0x0004000000040000ULL,Sentinel,10,11,11,8,0,0,false}
		};
		for (const auto &c : cases) {
			const auto event = classify(c.raw);
			TEST_REQUIRE(event.away.id == c.id && event.to.id == c.id);
			TEST_REQUIRE(event.away.counter == 0 && event.to.counter == 0);
			TEST_REQUIRE(!event.newQueue && event.detail == c.detail && event.engineClass == c.cls);
			TEST_REQUIRE(event.semaphoreWaitMode == c.semaphore);
			TEST_REQUIRE(event.kind == Kind::Invalid && handlerFor(event) == Handler::Invalid);
			State state; IO io; fresh(state, io);
			state.head = c.head; io.tail = c.tail;
			io.slots[c.index] = c.raw; io.slots[(c.index+1)%Capacity] = c.next;
			unsigned checks = 0, dispatched = 0;
			auto admit = [&](const Sample &sample) {
				++checks; TEST_REQUIRE(sample.raw == c.raw && sample.index == c.index);
				TEST_REQUIRE(sample.source == Source::HWSP && sample.retries == 0);
				return handlerFor(classify(sample.raw)) != Handler::Invalid;
			};
			auto accept = [&](const Sample &) { ++dispatched; return true; };
			TEST_REQUIRE(drain(state, io, admit, accept) == Error::Rejected);
			TEST_REQUIRE(state.head == c.head && checks == 1 && dispatched == 0 && io.writes == 0);
			TEST_REQUIRE(io.slots[c.index] == c.raw && io.slots[(c.index+1)%Capacity] == c.next);
			TEST_REQUIRE(drain(state, io, admit, accept) == Error::Rejected && checks == 1 && io.tailReads == 1);
		}
	}
	// CI211 paired-event minimal replay. The last accepted raw is a valid
	// new-queue lite restore, followed by the matching HWSP/MMIO rejection.
	// This is a CPU intake contract, NOT native handler/ownership proof.
	{
		constexpr uint64_t prior=0x0004000500040001ULL, rejected=0x0004000000040000ULL;
		const auto first=classify(prior), second=classify(rejected);
		TEST_REQUIRE(first.kind==Kind::LiteRestore && handlerFor(first)==Handler::NewQueue);
		TEST_REQUIRE(first.away==first.to && first.away.id==8 && first.away.counter==0);
		TEST_REQUIRE(first.newQueue && first.detail==5);
		TEST_REQUIRE(second.away==first.away && second.to==first.to);
		TEST_REQUIRE(!second.newQueue && second.detail==0 && second.kind==Kind::Invalid);
		State state; IO io; fresh(state,io); state.head=9; io.tail=11;
		io.slots[10]=prior; io.slots[11]=rejected;
		io.mmio[mmioOffset(10)/8]=prior; io.mmio[mmioOffset(11)/8]=rejected;
		uint64_t lastAccepted=Sentinel, consumed=807886;
		unsigned admissions=0, dispatches=0;
		auto admit=[&](const Sample &sample) {
			++admissions;
			TEST_REQUIRE(sample.source==Source::HWSP && sample.retries==0);
			return handlerFor(classify(sample.raw))!=Handler::Invalid;
		};
		// Capture the head at the callback boundary; assert after the drain.
		uint32_t headAtDispatch=UINT32_MAX;
		auto accept=[&](const Sample &sample) {
			TEST_REQUIRE(sample.raw==prior && io.slots[10]==Sentinel);
			headAtDispatch=state.head;
			++dispatches; lastAccepted=sample.raw; ++consumed; return true;
		};
		TEST_REQUIRE(drain(state,io,admit,accept)==Error::Rejected);
		TEST_REQUIRE(headAtDispatch==10);
		TEST_REQUIRE(lastAccepted==prior && consumed==807887 && state.head==10);
		TEST_REQUIRE(admissions==2 && dispatches==1 && io.writes==1 && io.mmioReads==0);
		TEST_REQUIRE(io.slots[11]==rejected && !submissionAllowed(state));
		TEST_REQUIRE(drain(state,io,admit,accept)==Error::Rejected && admissions==2 && dispatches==1);
	}
	// A qualified event still poisons before dispatch and advances exactly once.
	{
		State state; IO io; fresh(state, io); io.tail = 0;
		io.slots[0] = 0x03FF800000008001ULL;
		auto admit = [&](const Sample &sample) {
			TEST_REQUIRE(state.head == 11 && io.slots[0] == sample.raw && io.writes == 0);
			return handlerFor(classify(sample.raw)) == Handler::IdleToActive;
		};
		Consumer accept {io};
		TEST_REQUIRE(drain(state, io, admit, accept) == Error::None);
		TEST_REQUIRE(state.head == 0 && accept.samples.size() == 1 && io.writes == 1);
	}
	// Independent expected modular order for every valid head/tail combination.
	for (unsigned head = 0; head < 12; ++head) {
		for (unsigned tail = 0; tail < 12; ++tail) {
			State state; IO io; fresh(state, io); Consumer accept {io};
			state.head = head; io.tail = tail;
			for (unsigned i = 0; i < 12; ++i) io.slots[i] = 0x100000000ULL + i;
			TEST_REQUIRE(drain(state, io, accept) == Error::None);
			TEST_REQUIRE(accept.samples.size() == (tail + 12 - head) % 12);
			for (unsigned i = 0; i < accept.samples.size(); ++i) {
				TEST_REQUIRE(accept.samples[i].index == (head + 1 + i) % 12);
				TEST_REQUIRE(accept.samples[i].raw == 0x100000000ULL + accept.samples[i].index);
			}
			TEST_REQUIRE(io.tailReads == 1 && io.mmioReads == 0 && io.delays == 0);
			TEST_REQUIRE(io.writes == accept.samples.size());
			const auto count = accept.samples.size();
			TEST_REQUIRE(drain(state, io, accept) == Error::None && accept.samples.size() == count);
		}
	}
	// Tail visible before the entry; bounded HWSP retry recovers the later write.
	for (unsigned delay = 1; delay <= 10; ++delay) {
		State state; IO io; fresh(state, io); Consumer accept {io};
		io.tail = 0; io.publishAt = uint64_t{delay} * 1000;
		TEST_REQUIRE(drain(state, io, accept) == Error::None);
		TEST_REQUIRE(accept.samples[0].raw == io.publishValue);
		TEST_REQUIRE(accept.samples[0].source == Source::RetriedHWSP);
		TEST_REQUIRE(io.delays == delay && io.mmioReads == 0);
	}
	// Independent PRM bank offsets. Invalid gap contents must never be selected.
	const unsigned offsets[12] {0,8,16,24,32,40,80,88,96,104,112,120};
	for (unsigned index = 0; index < 12; ++index) {
		State state; IO io; fresh(state, io); Consumer accept {io};
		state.head = (index + 11) % 12; io.tail = index;
		io.mmio.fill(Sentinel); io.mmio[offsets[index] / 8] = 0x200000000ULL + index;
		TEST_REQUIRE(drain(state, io, accept) == Error::None);
		TEST_REQUIRE(accept.samples[0].raw == 0x200000000ULL + index);
		TEST_REQUIRE(accept.samples[0].source == Source::MMIO && io.delays == 10);
	}
	// Indexed MMIO can race a late HWSP publication. Conflicting values
	// must leave the actual HWSP slot, software head and later work intact.
	for (unsigned index = 0; index < Capacity; ++index) {
		for (bool agrees : {false, true}) {
			State state; IO io; fresh(state, io);
			const auto head = (index + Capacity - 1) % Capacity;
			state.head = head; io.tail = index;
			io.mmio.fill(Sentinel);
			const uint64_t raw = 0x03FF800000008001ULL;
			io.mmio[mmioOffset(index)/8] = raw;
			io.publishOnMMIO = true; io.publishIndex = index;
			io.publishValue = agrees ? raw : 0x0003000000030000ULL;
			unsigned admissions = 0, dispatches = 0;
			auto admit = [&](const Sample &sample) {
				++admissions; TEST_REQUIRE(sample.raw == raw && sample.source == Source::MMIO);
				return true;
			};
			auto accept = [&](const Sample &sample) {
				++dispatches; TEST_REQUIRE(sample.index == index && state.head == index);
				TEST_REQUIRE(io.slots[index] == Sentinel); return true;
			};
			const auto expected = agrees ? Error::None : Error::ConflictingSample;
			TEST_REQUIRE(drain(state, io, admit, accept) == expected);
			TEST_REQUIRE(io.mmioReads == 1 && io.delays == 10 && io.entryReads == (agrees ? 13U : 12U));
			if (agrees) {
				TEST_REQUIRE(admissions == 1 && dispatches == 1 && io.writes == 1);
			} else {
				TEST_REQUIRE(admissions == 0 && dispatches == 0 && io.writes == 0);
				TEST_REQUIRE(state.head == head && io.slots[index] == io.publishValue);
				io.tail = (index + 1) % Capacity;
				io.slots[io.tail] = 42;
				TEST_REQUIRE(drain(state, io, admit, accept) == expected);
				TEST_REQUIRE(io.tailReads == 1 && io.slots[io.tail] == 42);
			}
		}
	}
	// Reproduce a publication during the read-only admission callback.
	// MMIO was valid at its first cross-check, but not necessarily at commit.
	for (unsigned index=0; index<Capacity; ++index) {
		for (bool agrees : {false,true}) {
			State state; IO io; fresh(state,io);
			state.head=(index+Capacity-1)%Capacity;io.tail=index;
			io.mmio.fill(Sentinel);
			const uint64_t raw=0x03FF800000008001ULL;
			io.mmio[mmioOffset(index)/8]=raw;
			auto admit=[&](const Sample &sample) {
				TEST_REQUIRE(sample.raw==raw && sample.source==Source::MMIO);
				io.slots[index]=agrees?raw:0x0004000000040000ULL;
				return true;
			};
			Consumer consume{io};
			const auto result=drain(state,io,admit,consume);
			TEST_REQUIRE(result==(agrees?Error::None:Error::ConflictingSample));
			TEST_REQUIRE(io.writes==unsigned(agrees) && consume.samples.size()==unsigned(agrees));
			TEST_REQUIRE(state.head==(agrees?index:(index+Capacity-1)%Capacity));
			TEST_REQUIRE(io.slots[index]==(agrees?Sentinel:0x0004000000040000ULL));
		}
	}
	// A DMA write can arrive during the indexed fallback even if MMIO
	// returns its sentinel. Recheck the fresh slot without inventing a
	// completion, and admit it only through the normal semantic validator.
	for (unsigned index = 0; index < Capacity; ++index) {
		for (bool valid : {false, true}) {
			State state; IO io; fresh(state, io);
			const auto head = (index + Capacity - 1) % Capacity;
			state.head = head; io.tail = index; io.mmio.fill(Sentinel);
			io.publishOnMMIO = true; io.publishIndex = index;
			io.publishValue = valid ? 0x03FF800000008001ULL : 0x0004000000040000ULL;
			unsigned admissions = 0;
			auto admit = [&](const Sample &sample) {
				++admissions;
				TEST_REQUIRE(sample.raw == io.publishValue && sample.index == index);
				TEST_REQUIRE(sample.source == Source::RetriedHWSP && sample.retries == 10);
				return handlerFor(classify(sample.raw)) != Handler::Invalid;
			};
			Consumer accept {io};
			TEST_REQUIRE(drain(state, io, admit, accept) == (valid ? Error::None : Error::Rejected));
			TEST_REQUIRE(admissions == 1 && io.mmioReads == 1);
			TEST_REQUIRE(state.head == (valid ? index : head));
			TEST_REQUIRE(io.writes == (valid ? 1U : 0U));
			TEST_REQUIRE(accept.samples.size() == (valid ? 1U : 0U));
			TEST_REQUIRE(io.slots[index] == (valid ? Sentinel : io.publishValue));
		}
	}
	// Model a nested reset during a tail/fence/sample read. The first
	// latched failure wins even when the returned value is invalid.
	for (unsigned phase = 0; phase < 3; ++phase) {
		struct NestedIO : IO {
			State *state {};
			unsigned phase {};
			uint32_t readTail() {
				auto value = IO::readTail();
				if (phase == 0) { state->error = Error::ResetDuringDrain; return Capacity; }
				return value;
			}
			void readFence() {
				IO::readFence();
				if (phase == 1) state->error = Error::ReentrantDrain;
			}
			uint64_t readEntry(uint32_t i) {
				auto value = IO::readEntry(i);
				if (phase == 2) state->error = Error::ResetDuringDrain;
				return value;
			}
		} io;
		State state; fresh(state, io); io.state = &state; io.phase = phase;
		io.tail = 0; io.slots[0] = 0x03FF800000008001ULL;
		unsigned admitted = 0, accepted = 0;
		auto admit = [&](const Sample &) { ++admitted; return true; };
		auto consume = [&](const Sample &) { ++accepted; return true; };
		auto expected = phase == 1 ? Error::ReentrantDrain : Error::ResetDuringDrain;
		TEST_REQUIRE(drain(state, io, admit, consume) == expected);
		TEST_REQUIRE(state.error == expected && state.head == ResetIndex && !state.draining);
		TEST_REQUIRE(io.writes == 0 && admitted == 0 && accepted == 0);
		TEST_REQUIRE(io.slots[0] == 0x03FF800000008001ULL);
	}
	// Stop at every sample IO boundary after a nested reset latches failure.
	for (unsigned phase = 1; phase <= 35; ++phase) {
		struct FailedReadIO : IO {
			State *state {};
			unsigned phase {}, calls {};
			bool sampleStarted {};
			void step() {
				if (++calls == phase) TEST_REQUIRE(!initialize(*state, *this));
			}
			uint64_t readEntry(uint32_t i) {
				sampleStarted = true; step(); return IO::readEntry(i);
			}
			uint64_t nowNs() { step(); return IO::nowNs(); }
			void delayUs(unsigned n) { step(); IO::delayUs(n); }
			uint64_t readMMIO64(uint32_t offset) {
				step(); return IO::readMMIO64(offset);
			}
			void readFence() {
				if (sampleStarted) step();
				IO::readFence();
			}
		} io;
		State state; fresh(state, io); io.state = &state; io.phase = phase;
		io.tail = 0; io.advanceClock = false; io.mmio.fill(42);
		unsigned admissions = 0, dispatches = 0;
		auto admit = [&](const Sample &) { ++admissions; return true; };
		auto consume = [&](const Sample &) { ++dispatches; return true; };
		TEST_REQUIRE(drain(state, io, admit, consume) == Error::ResetDuringDrain);
		TEST_REQUIRE(io.calls == phase && state.head == ResetIndex && !state.draining);
		TEST_REQUIRE(io.writes == 0 && admissions == 0 && dispatches == 0);
		TEST_REQUIRE(io.slots[0] == Sentinel);
		TEST_REQUIRE(drain(state, io, admit, consume) == Error::ResetDuringDrain);
		TEST_REQUIRE(io.calls == phase);
	}
	// Unavailable data is terminal until reset; no handler or repeated dispatch.
	{
		State state; IO io; fresh(state, io); Consumer accept {io};
		io.tail = 0; io.mmio.fill(Sentinel); io.advanceClock = false;
		TEST_REQUIRE(drain(state, io, accept) == Error::Unavailable && io.delays == 10);
		TEST_REQUIRE(state.head == 11 && accept.samples.empty() && io.writes == 0);
		const auto reads = io.entryReads;
		TEST_REQUIRE(drain(state, io, accept) == Error::Unavailable && io.entryReads == reads);
	}
	// Rejection must not process the rest of the batch or replay consumed work.
	{
		State state; IO io; fresh(state, io); Consumer accept {io};
		io.tail = 3; io.slots.fill(0x1234); accept.rejectAt = 2;
		TEST_REQUIRE(drain(state, io, accept) == Error::Rejected);
		TEST_REQUIRE(state.head == 1 && accept.samples.size() == 2 && io.slots[2] == 0x1234);
		TEST_REQUIRE(drain(state, io, accept) == Error::Rejected && accept.samples.size() == 2);
		io.resetOrder.clear(); fresh(state, io);
		TEST_REQUIRE(drain(state, io, accept) == Error::None && accept.samples.size() == 2);
	}
	for (unsigned bad : {12U, 15U, UINT32_MAX}) {
		State state; IO io; fresh(state, io); Consumer accept {io}; io.tail = bad;
		TEST_REQUIRE(drain(state, io, accept) == Error::InvalidPointer && io.entryReads == 0);
	}
	// Several wraps with reuse must deliver new immutable values exactly once.
	{
		State state; IO io; fresh(state, io); Consumer accept {io};
		for (unsigned sequence = 0; sequence < 48; ++sequence) {
			io.tail = sequence % 12;
			io.slots[io.tail] = 0x100000000ULL + sequence;
			TEST_REQUIRE(drain(state, io, accept) == Error::None);
			TEST_REQUIRE(accept.samples.size() == sequence + 1);
			TEST_REQUIRE(accept.samples.back().raw == 0x100000000ULL + sequence);
		}
	}
	// The explicit callback-result contract preserves all preexisting errors.
	for (unsigned value = 0; value <= unsigned(Error::ResetDuringDrain); ++value) {
		const auto latched = static_cast<Error>(value);
		for (bool accepted : {false, true}) {
			const Error expected = value ? latched : (accepted ? Error::None : Error::Rejected);
			TEST_REQUIRE(callbackOutcome(latched, accepted) == expected);
		}
	}
	// Recursive entry through a callback must never acquire a second
	// consumer, overwrite the original error, or consume later work.
	for (bool duringAdmission : {false, true}) {
		for (bool callbackResult : {false, true}) {
			State state; IO io; fresh(state, io);
			io.tail = 1; io.slots[0] = 42; io.slots[1] = 43;
			unsigned outerAdmissions = 0, outerDispatches = 0, innerDispatches = 0;
			auto inner = [&](const Sample &) { ++innerDispatches; return true; };
			auto reenter = [&]() {
				TEST_REQUIRE(drain(state, io, inner) == Error::ReentrantDrain);
				TEST_REQUIRE(io.tailReads == 1 && innerDispatches == 0);
			};
			auto admit = [&](const Sample &) {
				++outerAdmissions;
				if (duringAdmission) reenter();
				return !duringAdmission || callbackResult;
			};
			auto accept = [&](const Sample &) {
				++outerDispatches; reenter(); return callbackResult;
			};
			TEST_REQUIRE(drain(state, io, admit, accept) == Error::ReentrantDrain);
			// An unchanged inner count is the explicit reentry invariant.
			TEST_REQUIRE(!state.draining && outerAdmissions == 1 && countIs("innerDispatches", innerDispatches, 0));
			TEST_REQUIRE(outerDispatches == unsigned(!duringAdmission));
			TEST_REQUIRE(state.head == (duringAdmission ? ResetIndex : 0));
			TEST_REQUIRE(io.writes == unsigned(!duringAdmission));
			TEST_REQUIRE(io.slots[0] == (duringAdmission ? 42 : Sentinel) && io.slots[1] == 43);
			TEST_REQUIRE(drain(state, io, inner) == Error::ReentrantDrain && io.tailReads == 1);
			io.resetOrder.clear(); fresh(state, io);
			io.tail = 0; io.slots[0] = 44;
			TEST_REQUIRE(drain(state, io, inner) == Error::None && innerDispatches == 1 && !state.draining);
		}
	}
	// Reset cannot clear live ring entries from a nested native callback.
	for (bool duringAdmission : {false, true}) {
		for (bool priorError : {false, true}) {
			State state; IO io; fresh(state, io);
			io.tail = 1; io.slots[0] = 42; io.slots[1] = 43;
			unsigned dispatched = 0, resetAttempts = 0;
			const auto expected = priorError ? Error::Rejected : Error::ResetDuringDrain;
			auto reset = [&]() {
				++resetAttempts;
				if (priorError) state.error = Error::Rejected;
				const auto writes = io.writes;
				const auto order = io.resetOrder;
				TEST_REQUIRE(!initialize(state, io));
				TEST_REQUIRE(state.error == expected && io.writes == writes);
				TEST_REQUIRE(io.resetOrder == order && io.tail == 1);
			};
			auto admit = [&](const Sample &) {
				if (duringAdmission) reset();
				return true;
			};
			auto accept = [&](const Sample &) {
				++dispatched; reset(); return true;
			};
			TEST_REQUIRE(drain(state, io, admit, accept) == expected);
			TEST_REQUIRE(resetAttempts == 1 && dispatched == unsigned(!duringAdmission));
			TEST_REQUIRE(!state.draining && state.head == (duringAdmission ? ResetIndex : 0));
			TEST_REQUIRE(io.slots[0] == (duringAdmission ? 42 : Sentinel) && io.slots[1] == 43);
			TEST_REQUIRE(drain(state, io, admit, accept) == expected && resetAttempts == 1);
			io.resetOrder.clear(); fresh(state, io);
			TEST_REQUIRE(state.error == Error::None);
		}
	}
	// Different engines may run independently under their native contracts.
	{
		State a, b; IO first, second; fresh(a, first); fresh(b, second);
		first.tail = second.tail = 0; first.slots[0] = 21; second.slots[0] = 22;
		Consumer consumeSecond {second};
		auto consumeFirst = [&](const Sample &) {
			TEST_REQUIRE(drain(b, second, consumeSecond) == Error::None);
			return true;
		};
		TEST_REQUIRE(drain(a, first, consumeFirst) == Error::None);
		TEST_REQUIRE(a.head == 0 && b.head == 0 && !a.draining && !b.draining);
		TEST_REQUIRE(first.writes == 1 && second.writes == 1 && consumeSecond.samples.size() == 1);
	}
	// Tail is a snapshot: arrivals during dispatch belong to the next batch.
	{
		State state; IO io; fresh(state, io);
		io.tail = 0; io.slots[0] = 42;
		unsigned calls = 0;
		auto accept = [&](const Sample &sample) {
			TEST_REQUIRE(sample.index == calls && sample.raw == 42 + calls);
			++calls;
			if (calls == 1) { io.slots[1] = 43; io.tail = 1; }
			return true;
		};
		TEST_REQUIRE(drain(state, io, accept) == Error::None && calls == 1);
		TEST_REQUIRE(drain(state, io, accept) == Error::None && calls == 2);
	}
	{
		State state; IO io; fresh(state, io); Consumer accept {io}; state.head = 12;
		TEST_REQUIRE(drain(state, io, accept) == Error::InvalidPointer && io.entryReads == 0);
		TEST_REQUIRE(io.tailReads == 0 && io.mmioReads == 0 && io.writes == 0);
		TEST_REQUIRE(drain(state, io, accept) == Error::InvalidPointer && io.tailReads == 0);
	}
	{
		State state; IO io; Consumer accept {io};
		TEST_REQUIRE(drain(state, io, accept) == Error::NotInitialized && io.tailReads == 0);
	}
    // Native construction has Error::None, hardwareReady=false. The
    // first submit may initialize it; a failed/initializing ring may not
    // submit or silently reset. Healthy native callbacks can submit while draining.
    for(unsigned error=0;error<=unsigned(Error::ResetDuringDrain);++error)
    for(unsigned head=0;head<=Capacity;++head)
    for(bool initializing:{false,true})for(bool draining:{false,true}) {
        State state;state.head=head;state.error=static_cast<Error>(error);
        state.initializing=initializing;state.draining=draining;
        TEST_REQUIRE(submissionAllowed(state)==(!error && head<Capacity && !initializing));
        TEST_REQUIRE(postingReadEligible(true,true,0,0x23a0U,state,true)==
               (!error && head<Capacity && !initializing));
    }
    // A healthy initial permission does not survive reset/rebind or failure.
    for(unsigned flags=0;flags<16;++flags) {
        const bool same=(flags&1U)!=0, ready=(flags&2U)!=0;
        const unsigned generation=(flags&4U)!=0?7U:8U;
        State state; state.error=(flags&8U)!=0?Error::Rejected:Error::None;
        state.draining=true;
        const State before=state;
        // Independent truth-table oracle: only same, ready, matching
        // generation and no error may retain the submission.
        TEST_REQUIRE(submissionStillOwned(same,ready,7,generation,state)==(flags==7U));
        // These checks intentionally enforce non-mutation of the input.
        TEST_REQUIRE(sameState(before,state));
    }
    // Posting read never admits a rejected event or changes the state.
    for(unsigned flags=0;flags<8;++flags)for(unsigned engine=0;engine<6;++engine)
    for(unsigned error=0;error<=unsigned(Error::ResetDuringDrain);++error)
    for(unsigned head=0;head<=Capacity;++head)for(auto reg:{0x23a0U,0x23a4U,0U,UINT32_MAX}) {
        State state;state.head=head;state.error=static_cast<Error>(error);
        state.draining=true;
        const State before=state;
        const bool expected=flags==7 && engine==0 && !error && head<Capacity && reg==0x23a0U;
        TEST_REQUIRE(postingReadEligible(flags&1,flags&2,engine,reg,state,flags&4)==expected);
        // The query must preserve the caller's state even in rejected cases.
        TEST_REQUIRE(sameState(before,state));
    }
    // The optional posting read must not access the ACK or pointer unless
    // the existing ownership gate remains true at the native submit boundary.
    for(bool qualified:{false,true})for(uint32_t ack:{0U,1U,2U,3U,UINT32_MAX}) {
        unsigned ackReads=0,posts=0;
        const bool expected=qualified && ack!=UINT32_MAX && (ack&2U);
        const bool posted=postingRead(qualified,[&]{++ackReads;return ack;},[&]{++posts;});
        TEST_REQUIRE(posted==expected);
        TEST_REQUIRE(ackReads==unsigned(qualified) && posts==unsigned(expected));
    }
    TEST_REQUIRE(handlerFor(classify(0x0004000000040000ULL))==Handler::Invalid);
	puts("CSB intake and PRM event classification passed, including r82 rejection without replay");
}
