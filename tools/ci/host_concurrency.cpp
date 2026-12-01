// Respect the recorder's externally serialized contract. This exercises a
// host mutex, not Apple native IRQ ownership or GPU memory ordering.
#include "kern_tgl_csb.hpp"
#include "kern_tgl_csb_recent.hpp"
#include <atomic>
#include "kern_xelp_flight_recorder.hpp"
#include <array>
#include "../../tests/test_check.hpp"
#include <mutex>
#include <thread>

// Exercise the actual non-spinning atomic gate, including competing
// appenders and readers. No external mutex protects History.
static void checkRecentHistory() {
    using namespace TGLCSBRecent;
    History<64> history;
    constexpr unsigned attemptsPerWriter=10000;
    std::atomic<unsigned> accepted{0},done{0};
    std::atomic<bool> start{false};
    std::array<std::thread,4> writers;
    for(unsigned worker=0;worker<writers.size();++worker) {
        writers[worker]=std::thread([&,worker] {
            while(!start.load(std::memory_order_acquire))std::this_thread::yield();
            for(unsigned n=0;n<attemptsPerWriter;++n) {
                Receipt receipt{};
                receipt.generation=worker+1;
                receipt.raw=(uint64_t{worker+1}<<32)|n;
                receipt.index=n%12;
                if(history.append(receipt))accepted.fetch_add(1,std::memory_order_relaxed);
            }
            done.fetch_add(1,std::memory_order_release);
        });
    }
    auto validate=[](const Receipt& receipt) {
        TEST_REQUIRE(receipt.sequence>0 && receipt.generation>=1 && receipt.generation<=4);
        TEST_REQUIRE((receipt.raw>>32)==receipt.generation);
        TEST_REQUIRE(uint32_t(receipt.raw)<attemptsPerWriter);
        TEST_REQUIRE(receipt.index==uint32_t(receipt.raw)%12);
    };
    std::thread reader([&] {
        start.store(true,std::memory_order_release);
        while(done.load(std::memory_order_acquire)<writers.size()) {
            Receipt rows[64]{};
            const auto count=history.snapshot(rows,64);
            for(unsigned i=0;i<count;++i) {
                validate(rows[i]);
                if(i)TEST_REQUIRE(rows[i-1].sequence==rows[i].sequence+1);
            }
        }
    });
    for(auto& writer:writers)writer.join();
    reader.join();
    const auto total=accepted.load();
    TEST_REQUIRE(total>0 && uint64_t{total}+history.drops()==writers.size()*attemptsPerWriter);
    Receipt rows[64]{};
    const auto count=history.snapshot(rows,64);
    TEST_REQUIRE(count==(total<64?total:64) && rows[0].sequence==total);
    for(unsigned i=0;i<count;++i) {
        validate(rows[i]);
        TEST_REQUIRE(rows[i].sequence==total-i);
    }
}

int main() {
    checkRecentHistory();
    using namespace XELPFlightRecorder;
    Recorder<64> recorder;
    recorder.reset(true);
    std::mutex lock;
    uint64_t timestamp=0;
    std::array<std::thread,4> workers;
    for(auto& worker:workers) worker=std::thread([&] {
        for(unsigned i=0;i<10000;++i) {
            auto event=TGLCSB::classify(0x0004000000040000ULL);
            TEST_REQUIRE(event.kind==TGLCSB::Kind::Invalid);
            std::lock_guard<std::mutex> guard(lock);
            TEST_REQUIRE(recorder.record(Kind::Framebuffer,++timestamp));
        }
    });
    for(auto& worker:workers) worker.join();
    TEST_REQUIRE(timestamp==40000 && recorder.size()==64 && recorder.overwritten()==39936);
    Event last{};
    TEST_REQUIRE(recorder.read(63,last) && last.sequence==40000);
}
