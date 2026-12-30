#include "../src/settings.hpp"
#include <iostream>
#include <cstdlib>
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
    CHECK(!validate(s));
    CHECK(interval(s) == 100);
    s.milliseconds = 0;
    CHECK(validate(s));
    s.hours = 999;
    s.minutes = 59;
    s.seconds = 59;
    s.milliseconds = 999;
    CHECK(!validate(s));
    CHECK(interval(s) == kMaxInterval);
    s.hours = 1000;
    CHECK(validate(s));
    s.hours = 0;
    s.minutes = 60;
    CHECK(validate(s));
    s.minutes = 0;
    s.seconds = 60;
    CHECK(validate(s));
    s.seconds = 0;
    s.milliseconds = 1000;
    CHECK(validate(s));
    s.milliseconds = 100;
    s.offset = 99;
    CHECK(!validate(s));
    CHECK(adjustedInterval(s, -1000) == 1);
    CHECK(adjustedInterval(s, 1000) == 199);
    s.offset = 100;
    CHECK(validate(s));
    s.offset = 0;
    s.button = 3;
    CHECK(validate(s));
    s.button = 2;
    s.doubleClick = 2;
    CHECK(validate(s));
    s.doubleClick = 1;
    s.repeat = 1;
    s.count = 0;
    CHECK(validate(s));
    s.count = kMaxRepeat;
    CHECK(!validate(s));
    s.fixed = 1;
    s.x = -1920;
    s.y = -1080;
    s.dark = 1;
    CHECK(!validHotkey(0, kEmergencyKey));
    CHECK(!validHotkey(1, 0x7B));
    CHECK(validHotkey(0, 'A'));
    CHECK(validHotkey(4, 'A'));
    CHECK(validHotkey(kCtrl, 'A'));
    CHECK(validHotkey(0, 0x70));
    CHECK(validHotkey(15, 0x87));
    CHECK(validHotkey(0, 0x25));
    CHECK(validHotkey(2, kEmergencyKey));
    CHECK(!validHotkey(16, 0x70));
    for (int vk : {0, 1, 2, 0x10, 0x11, 0x12, 0x5B, 0xA5, 255, 256})
        CHECK(!validHotkey(2, vk));
    s.modifiers = kCtrl | kShift;
    s.key = 'Q';
    Settings legacy = s, r;
    legacy.dark = 0;
    auto oldFile = serialize(legacy);
    oldFile.resize(oldFile.find("countdown="));
    CHECK(deserialize(oldFile, r));
    CHECK(r.delay == -1 && !r.pinned && !r.tray);
    CHECK(!deserialize(oldFile + "countdown=1\n", r));
    for (int delay : {-1, 0, 1, 3, 5}) {
        legacy.delay = delay;
        legacy.pinned = legacy.tray = 1;
        CHECK(deserialize(serialize(legacy), r));
        CHECK(r.delay == delay && r.pinned && r.tray);
    }
    auto v13 = serialize(legacy);
    v13.resize(v13.find("protect_clickory="));
    CHECK(deserialize(v13, r) && !r.protect && r.delay == 5 && r.pinned && r.tray);
    CHECK(!deserialize(v13 + "protect_clickory=2\n", r));
    CHECK(deserialize(v13 + "protect_clickory=1\n", r) && r.protect);
    legacy.delay = 2;
    CHECK(!deserialize(serialize(legacy), r));
    CHECK(r.dark == 0 && r.key == 'Q' && r.modifiers == (kCtrl | kShift));
    s.modifiers = 0;
    s.key = 0x6B; // numpad plus
    auto saved = serialize(s);
    CHECK(deserialize(saved, r));
    CHECK(serialize(r) == saved);
    CHECK(!deserialize(saved + "hours=2\n", r));
    CHECK(!deserialize(saved + "evil=1\n", r));
    CHECK(!deserialize(std::string(4097, 'x'), r));
    CHECK(!deserialize("hours=abc\n", r));
    CHECK(!deserialize("hours=1\n", r));
    CHECK(serialize(r) == saved);
    std::string bad = saved;
    bad.replace(bad.find("hours=0"), 7, "hours=2147483648");
    CHECK(!deserialize(bad, r));
    int value = 0;
    CHECK(parseInt("-2147483648", value));
    CHECK(value == std::numeric_limits<int>::min());
    CHECK(!parseInt("1x", value));
    CHECK(!parseInt("", value));
    CHECK(!parseInt(" 2", value));
    CHECK(normalizedCoordinate(-1920, -1920, 3840) == 8);
    CHECK(normalizedCoordinate(0, -1920, 3840) == 32776);
    CHECK(normalizedCoordinate(1919, -1920, 3840) == 65527);
    CHECK(normalizedCoordinate(-99999, 0, 1) == 32768);
    CHECK(normalizedCoordinate(1, 0, 0) == 0);
    CHECK(normalizedCoordinate(INT32_MAX, INT32_MIN, 1) == 32768);
    std::cout << "All settings, interval, hotkey, configuration and coordinate tests passed.\n";
}
