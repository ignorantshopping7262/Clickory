#pragma once
#include "settings.hpp"
#include <cstdint>

namespace clickory {
enum class Result : std::uint32_t {
    Completed,
    Stopped,
    InputBlocked,
    SelfTarget,
    PositionUnavailable,
    TimerFailed,
    InvalidSettings
};

// Pure automation policy, separated from Windows timing and input for deterministic
// tests. One caller owns the session. A click is a complete down/up pair (or two).
template <class Wait, class Cancelled, class Click, class Jitter>
Result runSequence(const Settings& s, int grace, Wait wait, Cancelled cancelled, Click click,
                   Jitter jitter) {
    if (validate(s) || grace < 0)
        return Result::InvalidSettings;
    if (grace) {
        auto r = wait(grace);
        if (r != Result::Completed)
            return r;
    }
    for (int i = 0; !s.repeat || i < s.count;) {
        auto r = wait(adjustedInterval(s, jitter()));
        if (r != Result::Completed)
            return r;
        if (cancelled())
            return Result::Stopped;
        r = click(s);
        if (r != Result::Completed)
            return r;
        if (s.repeat)
            ++i; // unlimited sessions cannot overflow a counter
    }
    return Result::Completed;
}
inline bool needsRelease(unsigned sent, bool fixed) {
    const unsigned move = fixed ? 1u : 0u;
    return sent > move && ((sent - move) & 1u) != 0;
}
} // namespace clickory
