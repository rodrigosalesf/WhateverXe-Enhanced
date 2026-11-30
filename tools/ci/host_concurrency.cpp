// Respect the recorder's externally serialized contract. This exercises a
// host mutex, not Apple native IRQ ownership or GPU memory ordering.
#include "kern_tgl_csb.hpp"
#include "kern_tgl_csb_recent.hpp"
#include <atomic>
#include "kern_xelp_flight_recorder.hpp"
#include <array>
#include <cassert>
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
        assert(receipt.sequence>0 && receipt.generation>=1 && receipt.generation<=4);
        assert((receipt.raw>>32)==receipt.generation);
        assert(uint32_t(receipt.raw)<attemptsPerWriter);
        assert(receipt.index==uint32_t(receipt.raw)%12);
    };
    std::thread reader([&] {
        start.store(true,std::memory_order_release);
        while(done.load(std::memory_order_acquire)<writers.size()) {
            Receipt rows[64]{};
            const auto count=history.snapshot(rows,64);
            for(unsigned i=0;i<count;++i) {
                validate(rows[i]);
                if(i)assert(rows[i-1].sequence==rows[i].sequence+1);
            }
        }
    });
    for(auto& writer:writers)writer.join();
    reader.join();
    const auto total=accepted.load();
    assert(total>0 && uint64_t{total}+history.drops()==writers.size()*attemptsPerWriter);
    Receipt rows[64]{};
    const auto count=history.snapshot(rows,64);
    assert(count==(total<64?total:64) && rows[0].sequence==total);
    for(unsigned i=0;i<count;++i) {
        validate(rows[i]);
        assert(rows[i].sequence==total-i);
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
            assert(event.kind==TGLCSB::Kind::Invalid);
            std::lock_guard<std::mutex> guard(lock);
            assert(recorder.record(Kind::Framebuffer,++timestamp));
        }
    });
    for(auto& worker:workers) worker.join();
    assert(timestamp==40000 && recorder.size()==64 && recorder.overwritten()==39936);
    Event last{};
    assert(recorder.read(63,last) && last.sequence==40000);
}
