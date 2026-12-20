// Host-only contract: callbacks can latch failure at every serialized boundary.
#include "kern_tgl_csb.hpp"
#include "test_check.hpp"
using namespace TGLCSB;

struct BoundaryIO {
    State &state;
    unsigned failurePhase, calls {}, clockReads {};
    Error failure;
    explicit BoundaryIO(State &target, unsigned phase, Error error)
        : state(target), failurePhase(phase), failure(error) {}
    void step() {
        if (++calls == failurePhase) state.error = failure;
    }
    bool resetPointers(uint32_t) { step(); return true; }
    void writeTail(uint32_t) { step(); }
    void flushEntriesAndTail() { step(); }
    void writeEntry(uint32_t, uint64_t) { step(); }
    uint32_t readTail() { step(); return 0; }
    void readFence() { step(); }
    uint64_t readEntry(uint32_t) { step(); return Sentinel; }
    uint64_t nowNs() { step(); return clockReads++ ? 10000 : 0; }
    void delayUs(unsigned) { step(); }
    uint64_t readMMIO64(uint32_t) { step(); return 42; }
};

int main() {
    for (unsigned phase=0; phase<=16; ++phase) {
        State state; state.head=5;
        BoundaryIO io(state,phase,Error::Unavailable);
        const bool initialized=initialize(state,io);
        TEST_REQUIRE(initialized==(phase==0));
        TEST_REQUIRE(io.calls==(phase ? phase : 16U));
        TEST_REQUIRE(state.error==(phase ? Error::Unavailable : Error::None));
        TEST_REQUIRE(state.head==(phase ? 5U : ResetIndex));
        TEST_REQUIRE(!state.initializing);
    }
    // MMIO fallback with no delay: 13 boundaries including admission,
    // the final cross-check, poisoning and the consumer callback.
    for (unsigned phase=0; phase<=13; ++phase) {
        State state; state.error=Error::None;
        BoundaryIO io(state,phase,Error::ResetDuringDrain);
        auto admit=[&](const Sample &) { io.step(); return true; };
        auto consume=[&](const Sample &) { io.step(); return true; };
        unsigned catchupChecks = 0;
        uint32_t caughtUp = 0;
        auto allowCatchup = [&] { ++catchupChecks; return false; };
        const Error result=drain(state,io,admit,consume,allowCatchup,caughtUp);
        TEST_REQUIRE(catchupChecks == (phase == 0 ? 1u : 0u) && caughtUp == 0);
        TEST_REQUIRE(result==(phase ? Error::ResetDuringDrain : Error::None));
        TEST_REQUIRE(io.calls==(phase ? phase : 13U));
        TEST_REQUIRE(state.error==result);
        TEST_REQUIRE(state.head==((phase==0 || phase==13) ? 0U : ResetIndex));
        TEST_REQUIRE(!state.draining);
    }
}
