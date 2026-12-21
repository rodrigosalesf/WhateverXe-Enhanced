#include "../WhateverXe/kern_xelp_flight_recorder.hpp"
#include "test_check.hpp"
#include <type_traits>

using namespace XELPFlightRecorder;

static void checkDisabledAndReset() {
    Recorder<3> recorder;
    Event event {};
    TEST_REQUIRE(!recorder.record(Kind::MMIOFailure, 10));
    TEST_REQUIRE(recorder.size() == 0 && recorder.overwritten() == 0);
    TEST_REQUIRE(!recorder.read(0, event));
    recorder.reset(true);
    TEST_REQUIRE(recorder.record(Kind::ForceWake, 10));
    TEST_REQUIRE(recorder.read(0, event));
    TEST_REQUIRE(event.sequence == 1 && event.kind == Kind::ForceWake && event.timestamp == 10);
    recorder.reset(false);
    TEST_REQUIRE(recorder.size() == 0 && !recorder.read(0, event));
    TEST_REQUIRE(!recorder.record(Kind::Recovery, 11));
    recorder.reset(true);
    TEST_REQUIRE(recorder.record(Kind::Recovery, 0));
    TEST_REQUIRE(recorder.read(0, event) && event.sequence == 1);
}

static void checkOverwriteAndOrdering() {
    Recorder<3> recorder;
    recorder.reset(true);
    TEST_REQUIRE(recorder.record(Kind::ForceWake, 1));
    TEST_REQUIRE(recorder.record(Kind::MMIOFailure, 2));
    TEST_REQUIRE(recorder.record(Kind::Timeout, 3));
    TEST_REQUIRE(recorder.overwritten() == 0);
    TEST_REQUIRE(recorder.record(Kind::Framebuffer, 4));
    TEST_REQUIRE(recorder.record(Kind::Recovery, 5));
    TEST_REQUIRE(recorder.size() == 3 && recorder.overwritten() == 2);
    Event event {};
    TEST_REQUIRE(recorder.read(0, event) && event.sequence == 3 && event.kind == Kind::Timeout);
    TEST_REQUIRE(recorder.read(1, event) && event.sequence == 4 && event.kind == Kind::Framebuffer);
    TEST_REQUIRE(recorder.read(2, event) && event.sequence == 5 && event.timestamp == 5);
    TEST_REQUIRE(!recorder.read(3, event));
    TEST_REQUIRE(event.sequence == 5);
}

static void checkFreeze() {
    Recorder<2> recorder;
    recorder.reset(true);
    TEST_REQUIRE(recorder.record(Kind::ForceWake, 1));
    TEST_REQUIRE(recorder.record(Kind::Timeout, 2));
    recorder.freeze();
    recorder.freeze();
    TEST_REQUIRE(!recorder.record(Kind::Recovery, 3));
    Event event {};
    TEST_REQUIRE(recorder.size() == 2 && recorder.overwritten() == 0);
    TEST_REQUIRE(recorder.read(1, event) && event.kind == Kind::Timeout && event.sequence == 2);
    recorder.reset(true);
    TEST_REQUIRE(recorder.record(Kind::Recovery, 3));
    TEST_REQUIRE(recorder.size() == 1 && recorder.read(0, event) && event.sequence == 1);
}

static void checkInvalidEvents() {
    Recorder<2> recorder;
    recorder.reset(true);
    TEST_REQUIRE(recorder.record(Kind::ForceWake, 10));
    TEST_REQUIRE(!recorder.record(Kind::Recovery, 9));
    // Deliberately exercise unnamed values of the fixed uint8_t enum.
    // The recorder must reject both; these are negative inputs, not valid events.
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
    const auto invalidZero = static_cast<Kind>(0);
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
    const auto invalidMax = static_cast<Kind>(255);
    const bool zeroAccepted = recorder.record(invalidZero, 11);
    const bool maxAccepted = recorder.record(invalidMax, 11);
    TEST_REQUIRE(!zeroAccepted && !maxAccepted);
    TEST_REQUIRE(recorder.record(Kind::Recovery, 10));
    Event event {};
    TEST_REQUIRE(recorder.read(1, event) && event.sequence == 2 && event.timestamp == 10);
    TEST_REQUIRE(recorder.overwritten() == 0);
}

static void checkSingleSlotAndRepeatedWrap() {
    Recorder<1> one;
    one.reset(true);
    TEST_REQUIRE(one.record(Kind::Timeout, 0));
    TEST_REQUIRE(one.record(Kind::Recovery, 1));
    Event event {};
    TEST_REQUIRE(one.size() == 1 && one.overwritten() == 1);
    TEST_REQUIRE(one.read(0, event) && event.sequence == 2 && event.kind == Kind::Recovery);
    Recorder<7> many;
    many.reset(true);
    for (uint64_t i = 0; i < 10000; ++i)
        TEST_REQUIRE(many.record(Kind::Framebuffer, i));
    TEST_REQUIRE(many.size() == 7 && many.overwritten() == 9993);
    TEST_REQUIRE(many.read(0, event) && event.sequence == 9994 && event.timestamp == 9993);
    TEST_REQUIRE(many.read(6, event) && event.sequence == 10000 && event.timestamp == 9999);
}

int main() {
    static_assert(std::is_trivially_copyable<Event>::value, "value-only event");
    checkDisabledAndReset();
    checkOverwriteAndOrdering();
    checkFreeze();
    checkInvalidEvents();
    checkSingleSlotAndRepeatedWrap();
}
