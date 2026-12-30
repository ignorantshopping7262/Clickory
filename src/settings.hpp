#pragma once
#include <algorithm>
#include <charconv>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

namespace clickory {
constexpr int kMaxHours = 999;
constexpr std::int64_t kMaxInterval = (999LL * 3600 + 59 * 60 + 59) * 1000 + 999;
constexpr int kMaxRepeat = 1000000000;
constexpr int kMaxOffset = 600000;
constexpr int kEmergencyKey = 0x77; // F8
constexpr int kAlt = 1, kCtrl = 2, kShift = 4;
struct Settings {
    int hours = 0, minutes = 0, seconds = 0, milliseconds = 100;
    int offset = 0;
    int button = 0, doubleClick = 0;
    int repeat = 0, count = 100;
    int fixed = 0, x = 0, y = 0;
    int modifiers = 0, key = 0x75; // F6
    int dark = 1;
    int delay = -1, pinned = 0, tray = 0, protect = 0;
};
inline std::int64_t interval(const Settings& s) {
    return (((std::int64_t{s.hours} * 60 + s.minutes) * 60 + s.seconds) * 1000 + s.milliseconds);
}
inline bool modifierKey(int key) {
    return (key >= 0x10 && key <= 0x12) || key == 0x5B || key == 0x5C ||
           (key >= 0xA0 && key <= 0xA5);
}
inline bool validHotkey(int modifiers, int key) {
    // RegisterHotKey decides availability. Exclude mouse buttons, modifiers,
    // debugger F12, synthetic input codes and the dedicated stop shortcut.
    return modifiers >= 0 && modifiers <= 15 && key >= 0x03 && key <= 0xFE &&
           (key == 3 || key >= 8) && !modifierKey(key) && key != 0x7B && key != 0xE5 &&
           key != 0xE7 && (modifiers || key != kEmergencyKey);
}
inline const char* validate(const Settings& s) {
    if (s.hours < 0 || s.hours > kMaxHours || s.minutes < 0 || s.minutes > 59 || s.seconds < 0 ||
        s.seconds > 59 || s.milliseconds < 0 || s.milliseconds > 999 || interval(s) < 1 ||
        interval(s) > kMaxInterval)
        return "Choose an interval of at least 1 ms; minutes and seconds 0-59, ms 0-999.";
    if (s.offset < 0 || s.offset > kMaxOffset || s.offset >= interval(s))
        return "Random offset must be smaller than the interval (maximum 600000 ms).";
    if (s.button < 0 || s.button > 2 || s.doubleClick < 0 || s.doubleClick > 1)
        return "Invalid mouse button or click type.";
    if (s.repeat < 0 || s.repeat > 1 || s.count < 1 || s.count > kMaxRepeat)
        return "Repeat count must be between 1 and 1000000000.";
    if (s.fixed < 0 || s.fixed > 1 || s.dark < 0 || s.dark > 1)
        return "Invalid position or theme.";
    if ((s.delay != -1 && s.delay != 0 && s.delay != 1 && s.delay != 3 && s.delay != 5) ||
        s.pinned < 0 || s.pinned > 1 || s.tray < 0 || s.tray > 1 || s.protect < 0 || s.protect > 1)
        return "Invalid countdown or window options.";
    if (!validHotkey(s.modifiers, s.key))
        return "Choose a valid hotkey, different from emergency stop F8.";
    return nullptr;
}
inline std::int64_t adjustedInterval(const Settings& s, std::int64_t delta) {
    return std::max<std::int64_t>(
        1, interval(s) + std::clamp(delta, -std::int64_t{s.offset}, std::int64_t{s.offset}));
}
inline bool parseInt(std::string_view text, int& value) {
    if (text.empty())
        return false;
    auto r = std::from_chars(text.data(), text.data() + text.size(), value);
    return r.ec == std::errc{} && r.ptr == text.data() + text.size();
}
struct Field {
    const char* name;
    int Settings::* member;
};
inline constexpr Field fields[] = {{"hours", &Settings::hours},
                                   {"minutes", &Settings::minutes},
                                   {"seconds", &Settings::seconds},
                                   {"milliseconds", &Settings::milliseconds},
                                   {"random_offset_ms", &Settings::offset},
                                   {"button", &Settings::button},
                                   {"double_click", &Settings::doubleClick},
                                   {"repeat_mode", &Settings::repeat},
                                   {"repeat_count", &Settings::count},
                                   {"fixed_position", &Settings::fixed},
                                   {"x", &Settings::x},
                                   {"y", &Settings::y},
                                   {"hotkey_modifiers", &Settings::modifiers},
                                   {"hotkey_vk", &Settings::key},
                                   {"dark_theme", &Settings::dark},
                                   {"countdown", &Settings::delay},
                                   {"always_on_top", &Settings::pinned},
                                   {"minimize_to_tray", &Settings::tray},
                                   {"protect_clickory", &Settings::protect}};
inline std::string serialize(const Settings& s) {
    std::string out =
        "# Clickory settings v1\n# button: 0 left, 1 right, 2 middle; repeat_mode: 0 unlimited, 1 "
        "count\n# hotkey_modifiers: 1 Alt, 2 Ctrl, 4 Shift, 8 Win (combine by addition)\n";
    for (auto f : fields)
        out += std::string(f.name) + "=" + std::to_string(s.*(f.member)) + "\n";
    return out;
}
// Strict bounded input. Malformed or invalid configuration is rejected as a whole.
inline bool deserialize(std::string_view text, Settings& out) {
    if (text.empty() || text.size() > 4096)
        return false;
    Settings s;
    unsigned seen = 0;
    while (!text.empty()) {
        auto n = text.find('\n');
        auto line = text.substr(0, n);
        if (!line.empty() && line.back() == '\r')
            line.remove_suffix(1);
        text = n == std::string_view::npos ? std::string_view{} : text.substr(n + 1);
        if (line.empty() || line.front() == '#')
            continue;
        auto eq = line.find('=');
        if (eq == std::string_view::npos)
            return false;
        bool found = false;
        for (unsigned i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i) {
            if (line.substr(0, eq) == fields[i].name) {
                if ((seen & (1u << i)) || !parseInt(line.substr(eq + 1), s.*(fields[i].member)))
                    return false;
                seen |= 1u << i;
                found = true;
                break;
            }
        }
        if (!found)
            return false;
    }
    constexpr unsigned legacy = (1u << 15) - 1;
    constexpr unsigned v13 = (1u << 18) - 1;
    constexpr unsigned current = (1u << (sizeof(fields) / sizeof(fields[0]))) - 1;
    if ((seen != legacy && seen != v13 && seen != current) || validate(s))
        return false;
    out = s;
    return true;
}
// Pixel-center normalization for SendInput virtual-desktop absolute coordinates.
inline int normalizedCoordinate(int pixel, int origin, int extent) {
    if (extent <= 0)
        return 0;
    auto p = std::clamp(std::int64_t{pixel} - origin, std::int64_t{0}, std::int64_t{extent} - 1);
    return static_cast<int>(
        std::clamp((p * 65536 + 32768) / extent, std::int64_t{0}, std::int64_t{65535}));
}
} // namespace clickory
