// Respect the recorder's externally serialized contract. This exercises a
// host mutex, not Apple native IRQ ownership or GPU memory ordering.
#include "kern_tgl_csb.hpp"
#include "kern_xelp_flight_recorder.hpp"
#include <array>
#include <cassert>
#include <mutex>
#include <thread>

int main() {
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
