#include "../src/engine.hpp"
#include <iostream>
#include <vector>
#include <climits>
using namespace clickory;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            std::cerr << "FAIL line " << __LINE__ << ": " #x "\n";                                 \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

int main() {
    Settings s;
    s.repeat = 1;
    s.count = 4;
    s.milliseconds = 10;
    s.offset = 3;
    int clicks = 0, waitCount = 0, jitterCount = 0;
    std::vector<std::int64_t> waits;
    auto wait = [&](std::int64_t ms) {
        ++waitCount;
        waits.push_back(ms);
        return Result::Completed;
    };
    auto click = [&](const Settings& v) {
        if (v.button != s.button || v.doubleClick != s.doubleClick)
            return Result::InvalidSettings;
        ++clicks;
        return Result::Completed;
    };
    auto never = [] { return false; };
    auto random = [&] { return (++jitterCount % 2) ? -3 : 3; };
    CHECK(runSequence(s, 1000, wait, never, click, random) == Result::Completed);
    CHECK(clicks == 4 && waitCount == 5 && jitterCount == 4);
    CHECK((waits == std::vector<std::int64_t>{1000, 7, 13, 7, 13}));
    clicks = 0;
    waitCount = 0;
    s.repeat = 0;
    CHECK(
        runSequence(s, 0, wait, [&] { return waitCount >= 5; }, click, random) == Result::Stopped);
    CHECK(clicks == 4 && waitCount == 5);
    clicks = 0;
    CHECK(runSequence(
              s, 0, [](auto) { return Result::Stopped; }, never, click, random) == Result::Stopped);
    CHECK(clicks == 0);
    CHECK(runSequence(
              s, 1000, [](auto) { return Result::TimerFailed; }, never, click, random) ==
          Result::TimerFailed);
    CHECK(clicks == 0);
    CHECK(runSequence(s, 0, wait, [] { return true; }, click, random) == Result::Stopped);
    CHECK(clicks == 0);
    CHECK(runSequence(
              s, 0, wait, never, [](const Settings&) { return Result::InputBlocked; }, random) ==
          Result::InputBlocked);
    CHECK(runSequence(
              s, 0, wait, never, [](const Settings&) { return Result::PositionUnavailable; },
              random) == Result::PositionUnavailable);
    s.milliseconds = 1;
    s.offset = 0;
    s.repeat = 1;
    s.count = 1;
    s.button = 2;
    s.doubleClick = 1;
    CHECK(runSequence(s, 0, wait, never, click, [] { return LLONG_MAX; }) == Result::Completed);
    CHECK(waits.back() == 1);
    s.milliseconds = 0;
    CHECK(runSequence(s, 0, wait, never, click, random) == Result::InvalidSettings);
    s.milliseconds = 1;
    CHECK(runSequence(s, -1, wait, never, click, random) == Result::InvalidSettings);
    for (unsigned i = 0; i <= 4; ++i)
        CHECK(needsRelease(i, false) == (i == 1 || i == 3));
    for (unsigned i = 0; i <= 5; ++i)
        CHECK(needsRelease(i, true) == (i == 2 || i == 4));
    std::cout << "Automation sequence, exact repeats, jitter, grace, cancellation, error and "
                 "release tests passed.\n";
}
