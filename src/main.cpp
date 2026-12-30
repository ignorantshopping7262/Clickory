#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#include <uxtheme.h>
#include <dwmapi.h>
#include <array>
#include <atomic>
#include <shellapi.h>
#include "updates.hpp"
#include <cmath>
#include <memory>
#include <process.h>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include "engine.hpp"

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

namespace {
using clickory::Settings;
constexpr wchar_t kClass[] = L"Clickory.Main.1";
constexpr wchar_t kPickerClass[] = L"Clickory.Picker.1";
constexpr UINT WM_DONE = WM_APP + 1, WM_PICKED = WM_APP + 2;
constexpr UINT_PTR SAVE_TIMER = 1;
constexpr int CLIENT_W = 430, CLIENT_H = 510;
enum : int {
    ID_H = 100,
    ID_M,
    ID_S,
    ID_MS,
    ID_OFFSET,
    ID_BUTTON,
    ID_TYPE,
    ID_REPEAT,
    ID_COUNT,
    ID_POSITION,
    ID_X,
    ID_Y,
    ID_PICK,
    ID_KEY,
    ID_START,
    ID_STOP,
    ID_PROFILES,
    ID_OPTIONS,
    ID_DELAY,
    ID_TIMING,
    ID_PRESET = 130,
    ID_MOUSE = 140,
    ID_KIND = 143,
    ID_MODE = 145,
    ID_TARGET = 147
};
constexpr UINT WM_TRAY = WM_APP + 3;
constexpr UINT_PTR UPDATE_TIMER = 3;
constexpr UINT_PTR LIVE_TIMER = 2;
constexpr int speeds[] = {1, 5, 10, 20, 50};
constexpr int delays[] = {-1, 0, 1, 3, 5};
constexpr int EMERGENCY_ID = 10, HOTKEY_A = 11, HOTKEY_B = 12;

struct Handle {
    HANDLE value = nullptr;
    explicit Handle(HANDLE h = nullptr) : value(h) {}
    ~Handle() {
        if (value && value != INVALID_HANDLE_VALUE)
            CloseHandle(value);
    }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    explicit operator bool() const {
        return value && value != INVALID_HANDLE_VALUE;
    }
};
std::wstring wide(std::string_view s) {
    return std::wstring(s.begin(), s.end());
}
bool localPath(const std::wstring& path) {
    // No UNC paths or mapped remote drives. Determine the directory through a trusted
    // path to the executable; no environment-variable or registry configuration.
    if (path.size() < 3 || path[1] != L':' || path[2] != L'\\')
        return false;
    wchar_t root[] = {path[0], L':', L'\\', 0};
    UINT type = GetDriveTypeW(root);
    return type == DRIVE_FIXED || type == DRIVE_REMOVABLE || type == DRIVE_RAMDISK;
}
// Reject each directory component before opening it. Checking only the final
// resolved path could already have followed an intermediate symlink to a share.
bool ordinaryDirectoryPath(const std::wstring& path) {
    if (!localPath(path))
        return false;
    for (std::size_t start = 3;;) {
        const auto end = path.find(L'\\', start);
        const std::wstring prefix = path.substr(0, end);
        const DWORD attributes = GetFileAttributesW(prefix.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY) ||
            (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
            return false;
        if (end == std::wstring::npos)
            return true;
        start = end + 1;
    }
}
std::wstring configPath() {
    std::wstring path(32768, L'\0');
    DWORD n = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (!n || n >= path.size())
        return {};
    path.resize(n);
    if (!localPath(path))
        return {};
    auto slash = path.find_last_of(L'\\');
    if (slash == std::wstring::npos)
        return {};
    path.resize(slash == 2 ? slash + 1 : slash);
    if (!ordinaryDirectoryPath(path))
        return {};
    Handle directory(
        CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                    FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (!directory)
        return {};
    BY_HANDLE_FILE_INFORMATION directoryInfo{};
    if (!GetFileInformationByHandle(directory.value, &directoryInfo) ||
        (directoryInfo.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
        return {};
    std::wstring resolved(32768, L'\0');
    DWORD len = GetFinalPathNameByHandleW(directory.value, resolved.data(),
                                          static_cast<DWORD>(resolved.size()),
                                          FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (!len || len >= resolved.size())
        return {};
    resolved.resize(len);
    if (resolved.rfind(L"\\\\?\\", 0) == 0)
        resolved.erase(0, 4);
    if (!ordinaryDirectoryPath(resolved))
        return {};
    if (resolved.back() != L'\\')
        resolved += L'\\';
    return resolved + L"Clickory.ini";
}
enum class LoadResult { Missing, Ok, Invalid, Unavailable };
LoadResult loadSettings(const std::wstring& path, Settings& s) {
    if (path.empty())
        return LoadResult::Unavailable;
    Handle file(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (!file)
        return GetLastError() == ERROR_FILE_NOT_FOUND ? LoadResult::Missing
                                                      : LoadResult::Unavailable;
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(file.value, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
        info.nFileSizeHigh || info.nFileSizeLow > 4096 || info.nNumberOfLinks != 1)
        return LoadResult::Invalid;
    std::string bytes(info.nFileSizeLow, '\0');
    DWORD got = 0;
    if (!ReadFile(file.value, bytes.data(), static_cast<DWORD>(bytes.size()), &got, nullptr) ||
        got != bytes.size())
        return LoadResult::Invalid;
    return clickory::deserialize(bytes, s) ? LoadResult::Ok : LoadResult::Invalid;
}
bool saveSettings(const std::wstring& path, const Settings& s) {
    if (path.empty() || clickory::validate(s))
        return false;
    // Refuse to replace a symlink or directory. The temporary file is exclusively
    // created and removed on failure; no other path is written.
    DWORD a = GetFileAttributesW(path.c_str());
    if (a != INVALID_FILE_ATTRIBUTES &&
        (a & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)))
        return false;
    std::wstring temp = path + L".tmp." + std::to_wstring(GetCurrentProcessId()) + L"." +
                        std::to_wstring(GetTickCount64());
    bool ok = false;
    {
        Handle f(CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                             FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!f)
            return false;
        auto bytes = clickory::serialize(s);
        DWORD written = 0;
        ok =
            WriteFile(f.value, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) &&
            written == bytes.size() && FlushFileBuffers(f.value);
    }
    if (ok)
        ok = MoveFileExW(temp.c_str(), path.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    if (!ok)
        DeleteFileW(temp.c_str());
    return ok;
}
bool monitorPoint(int x, int y) {
    return MonitorFromPoint(POINT{x, y}, MONITOR_DEFAULTTONULL) != nullptr;
}

using clickory::Result;
struct InputBatch {
    std::array<INPUT, 5> events{};
    UINT n = 0;
    DWORD up = 0;
    void add(DWORD flags, LONG x = 0, LONG y = 0) {
        auto& e = events[n++];
        e.type = INPUT_MOUSE;
        e.mi.dx = x;
        e.mi.dy = y;
        e.mi.dwFlags = flags;
    }
};
Result makeBatch(const Settings& s, InputBatch& b) {
    if (s.button < 0 || s.button > 2 || s.doubleClick < 0 || s.doubleClick > 1)
        return Result::InvalidSettings;
    if (s.fixed) {
        if (!monitorPoint(s.x, s.y))
            return Result::PositionUnavailable;
        int left = GetSystemMetrics(SM_XVIRTUALSCREEN), top = GetSystemMetrics(SM_YVIRTUALSCREEN);
        int width = GetSystemMetrics(SM_CXVIRTUALSCREEN),
            height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
        if (width <= 0 || height <= 0)
            return Result::PositionUnavailable;
        b.add(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK,
              clickory::normalizedCoordinate(s.x, left, width),
              clickory::normalizedCoordinate(s.y, top, height));
    }
    const DWORD down[] = {MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_RIGHTDOWN, MOUSEEVENTF_MIDDLEDOWN};
    const DWORD up[] = {MOUSEEVENTF_LEFTUP, MOUSEEVENTF_RIGHTUP, MOUSEEVENTF_MIDDLEUP};
    b.up = up[s.button];
    b.add(down[s.button]);
    b.add(b.up);
    if (s.doubleClick) {
        b.add(down[s.button]);
        b.add(b.up);
    }
    return Result::Completed;
}
bool unsafeTarget(const Settings& s, HWND window) {
    POINT pt{s.x, s.y};
    if (!s.fixed && !GetCursorPos(&pt))
        return true;
    RECT bounds{};
    if (s.protect && window && IsWindowVisible(window) && !IsIconic(window)) {
        if (!GetWindowRect(window, &bounds))
            return true;
        InflateRect(&bounds, 2, 2);
        if (PtInRect(&bounds, pt))
            return true;
    }
    DWORD pid = 0;
    HWND hit = WindowFromPoint(pt);
    if (!hit || !GetWindowThreadProcessId(hit, &pid))
        return true;
    if (!s.protect)
        return false;
    if (pid == GetCurrentProcessId())
        return true;
    if (window && !IsWindowVisible(window)) {
        // Avoid synchronous Explorer IPC on the timing thread. Protect the whole
        // taskbar and notification overflow when our icon may be present.
        wchar_t cls[80]{};
        if (!GetClassNameW(GetAncestor(hit, GA_ROOT), cls, 80))
            return true;
        if (!lstrcmpW(cls, L"Shell_TrayWnd") || !lstrcmpW(cls, L"Shell_SecondaryTrayWnd") ||
            !lstrcmpW(cls, L"NotifyIconOverflowWindow") ||
            !lstrcmpW(cls, L"TopLevelWindowForOverflowXamlIsland"))
            return true;
    }
    return false;
}
Result inject(const Settings& s, HWND window, HANDLE cancel) {
    InputBatch b;
    auto result = makeBatch(s, b);
    if (result != Result::Completed)
        return result;
    // Send balanced down/up events as a single input batch. If partially accepted,
    // a final best-effort release prevents leaving an injected button depressed.
    if (unsafeTarget(s, window))
        return Result::SelfTarget;
    if (WaitForSingleObject(cancel, 0) != WAIT_TIMEOUT)
        return Result::Stopped;
    UINT sent = SendInput(b.n, b.events.data(), sizeof(INPUT));
    if (sent != b.n) {
        if (clickory::needsRelease(sent, s.fixed != 0)) {
            INPUT release{};
            release.type = INPUT_MOUSE;
            release.mi.dwFlags = b.up;
            SendInput(1, &release, sizeof(INPUT));
        }
        return Result::InputBlocked;
    }
    return Result::Completed;
}
Result waitInterval(HANDLE stop, HANDLE timer, std::int64_t ticks) {
    LARGE_INTEGER due{};
    due.QuadPart = -ticks;
    if (!SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE))
        return Result::TimerFailed;
    HANDLE handles[] = {stop, timer};
    DWORD w = WaitForMultipleObjects(2, handles, FALSE, INFINITE);
    return w == WAIT_OBJECT_0       ? Result::Stopped
           : w == WAIT_OBJECT_0 + 1 ? Result::Completed
                                    : Result::TimerFailed;
}
using ClickFunction = Result (*)(const Settings&);
Result runClicks(const Settings& s, HANDLE stop, int grace, ClickFunction click,
                 std::atomic_uint64_t* total = nullptr, HWND window = nullptr) {
    Handle timer(CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                        TIMER_MODIFY_STATE | SYNCHRONIZE));
    if (!timer)
        timer.value = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    if (!timer)
        return Result::TimerFailed;
    LARGE_INTEGER qpc{};
    QueryPerformanceCounter(&qpc);
    std::uint64_t rng = static_cast<std::uint64_t>(qpc.QuadPart) ^ GetTickCount64();
    if (!rng)
        rng = 0x9e3779b97f4a7c15ULL;
    // This local PRNG is used for interval variation, not cryptography.
    auto jitter = [&]() -> std::int64_t {
        if (!s.offset)
            return 0;
        const auto range = static_cast<std::uint64_t>(2 * s.offset + 1);
        // Rejection sampling avoids modulo bias, without an unbounded interval.
        std::uint64_t r;
        do {
            rng ^= rng >> 12;
            rng ^= rng << 25;
            rng ^= rng >> 27;
            r = rng * 0x2545F4914F6CDD1DULL;
        } while (r < (0ULL - range) % range);
        return static_cast<std::int64_t>(r % range) - s.offset;
    };
    LARGE_INTEGER frequency{}, last{};
    QueryPerformanceFrequency(&frequency);
    auto wait = [&](std::int64_t ms) {
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        // Subtract work since the last wake, but never replay a missed deadline.
        auto ticks = ms * 10000LL;
        if (last.QuadPart) {
            auto elapsed = now.QuadPart - last.QuadPart;
            auto cost = elapsed > 0 && elapsed < frequency.QuadPart
                            ? elapsed * 10000000LL / frequency.QuadPart
                            : 0;
            if (cost > 0 && cost < ticks / 2)
                ticks -= cost;
        }
        auto result = waitInterval(stop, timer.value, ticks);
        QueryPerformanceCounter(&last);
        return result;
    };
    auto perform = [&](const Settings& config) {
        auto result = click ? click(config) : inject(config, window, stop);
        if (total && result == Result::Completed)
            total->fetch_add(1 + config.doubleClick, std::memory_order_relaxed);
        return result;
    };
    return clickory::runSequence(
        s, grace, wait, [&] { return WaitForSingleObject(stop, 0) != WAIT_TIMEOUT; }, perform,
        jitter);
}

struct WorkerArgs {
    Settings config;
    HANDLE cancel;
    HWND destination;
    int grace;
    std::atomic_uint64_t* total;
};
unsigned __stdcall workerEntry(void* raw) {
    std::unique_ptr<WorkerArgs> args(static_cast<WorkerArgs*>(raw));
    auto result =
        runClicks(args->config, args->cancel, args->grace, nullptr, args->total, args->destination);
    PostMessageW(args->destination, WM_DONE, static_cast<WPARAM>(result), 0);
    return 0;
}
struct Colors {
    COLORREF background, surface, ink, muted, border, accent, accentText, status, danger;
};
Colors palette() {
    return {RGB(12, 15, 21),    RGB(27, 32, 42),   RGB(244, 246, 251),
            RGB(170, 179, 196), RGB(45, 54, 70),   RGB(20, 107, 255),
            RGB(255, 255, 255), RGB(75, 227, 168), RGB(255, 112, 121)};
}
COLORREF mix(COLORREF a, COLORREF b, double amount) {
    auto channel = [amount](int x, int y) { return x + (y - x) * amount + .5; };
    return RGB(channel(GetRValue(a), GetRValue(b)), channel(GetGValue(a), GetGValue(b)),
               channel(GetBValue(a), GetBValue(b)));
}
// Solid center and straight edges, with subpixel coverage at each corner.
void panel(HDC dc, RECT r, int radius, COLORREF base, COLORREF fill, COLORREF edge) {
    auto brush = GetStockObject(DC_BRUSH);
    auto old = SetDCBrushColor(dc, edge);
    FillRect(dc, &r, static_cast<HBRUSH>(brush));
    RECT inside = r;
    InflateRect(&inside, -1, -1);
    SetDCBrushColor(dc, fill);
    FillRect(dc, &inside, static_cast<HBRUSH>(brush));
    SetDCBrushColor(dc, old);
    for (int i = 0; i < radius; ++i) {
        for (int j = 0; j < radius; ++j) {
            double u = radius - i - .5, v = radius - j - .5;
            double depth = radius + .5 - std::sqrt(u * u + v * v);
            if (depth >= 2 && i && j)
                continue;
            COLORREF c = depth < 1 ? mix(base, edge, std::max(0., depth))
                                   : mix(edge, fill, std::min(1., depth - 1));
            for (int a : {int(r.left + i), int(r.right - i - 1)})
                for (int b : {int(r.top + j), int(r.bottom - j - 1)})
                    SetPixelV(dc, a, b, c);
        }
    }
}
std::wstring shortcutName(int mods, int vk) {
    std::wstring name;
    if (mods & MOD_CONTROL)
        name += L"Ctrl + ";
    if (mods & MOD_ALT)
        name += L"Alt + ";
    if (mods & MOD_SHIFT)
        name += L"Shift + ";
    if (mods & MOD_WIN)
        name += L"Win + ";
    if (vk >= VK_F1 && vk <= VK_F24)
        return name + L"F" + std::to_wstring(vk - VK_F1 + 1);
    UINT scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC_EX);
    LONG bits = static_cast<LONG>((scan & 255) << 16);
    if ((scan >> 8) == 0xE0)
        bits |= 1 << 24;
    wchar_t label[64]{};
    if (scan && GetKeyNameTextW(bits, label, 64))
        return name + label;
    return name + L"VK " + std::to_wstring(vk);
}
LRESULT CALLBACK LocalEditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR) {
    if (msg == WM_COPY || msg == WM_CUT || msg == WM_PASTE || msg == WM_CONTEXTMENU)
        return 0;
    if (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) {
        const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0,
                   shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        if ((ctrl && (wp == 'C' || wp == 'V' || wp == 'X' || wp == VK_INSERT)) ||
            (shift && (wp == VK_INSERT || wp == VK_DELETE)))
            return 0;
    }
    if (msg == WM_CHAR && (wp == 3 || wp == 22 || wp == 24))
        return 0;
    if (msg == WM_NCDESTROY)
        RemoveWindowSubclass(hwnd, LocalEditProc, id);
    return DefSubclassProc(hwnd, msg, wp, lp);
}
UINT dpiFor(HWND hwnd) {
    // The exported DPI helper appeared in Windows 10 1607; resolve only this
    // known system DLL's function and fall back on the classic API if absent.
    using Fn = UINT(WINAPI*)(HWND);
    auto fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow")));
    if (fn) {
        UINT d = fn(hwnd);
        if (d)
            return d;
    }
    HDC dc = GetDC(hwnd);
    if (!dc)
        return 96;
    int d = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(hwnd, dc);
    return d > 0 ? static_cast<UINT>(d) : 96;
}
bool adjustForDpi(RECT& r, DWORD style, DWORD ex, UINT dpi) {
    using Fn = BOOL(WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);
    auto fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "AdjustWindowRectExForDpi")));
    if (fn)
        return fn(&r, style, FALSE, ex, dpi) != FALSE;
    return AdjustWindowRectEx(&r, style, FALSE, ex) != FALSE;
}
struct Control {
    HWND hwnd;
    int x, y, w, h;
    bool large = false;
};
class App {
  public:
    HWND hwnd = nullptr, picker = nullptr;
    HINSTANCE inst;
    Settings saved;
    std::wstring path, status = L"Stopped", detail = L"F6 start / stop  |  F8 emergency stop";
    Colors colors = palette();
    HBRUSH bg = nullptr, surface = nullptr;
    HFONT font = nullptr, titleFont = nullptr, metricFont = nullptr;
    UINT dpi = 96, nativeDpi = 96;
    std::vector<Control> controls;
    std::atomic_uint64_t total{0};
    uint64_t activeAt = 0, sampleTime = 0, sampleClicks = 0;
    unsigned cps = 0;
    int mouse = 0, kind = 0, mode = 0, target = 0;
    HWND delay{}, profiles{}, options{}, timing{}, speedTitle{}, xLabel{}, yLabel{};
    std::array<HWND, 5> units{};
    bool custom = false;
    bool inTray = false, menuOpen = false;
    UINT taskbar = RegisterWindowMessageW(L"TaskbarCreated");
    Handle updateThread;
    std::shared_ptr<std::wstring> updateResult;
    static unsigned __stdcall updateEntry(void* raw) {
        std::unique_ptr<std::shared_ptr<std::wstring>> result(
            static_cast<std::shared_ptr<std::wstring>*>(raw));
        try {
            **result = updates::check();
        } catch (...) {
        }
        return 0;
    }
    HWND hovered = nullptr;
    HWND h{}, m{}, s{}, ms{}, offset{}, count{}, x{}, y{}, pick{}, key{}, start{}, stop{};
    Handle cancel;
    Handle worker;
    bool running = false, stopping = false, initializing = true, emergencyRegistered = false,
         activeRegistered = false, loadWarning = false, hasSaved = false;
    bool binding = false;
    int activeId = HOTKEY_A, registeredMods = 0, registeredKey = 0;
    POINT picked{};
    explicit App(HINSTANCE i) : inst(i) {}
    ~App() {
        if (cancel)
            SetEvent(cancel.value);
        joinWorker();
        if (metricFont)
            DeleteObject(metricFont);
        if (font)
            DeleteObject(font);
        if (titleFont)
            DeleteObject(titleFont);
        if (bg)
            DeleteObject(bg);
        if (surface)
            DeleteObject(surface);
    }
    void joinWorker() {
        if (worker) {
            WaitForSingleObject(worker.value, INFINITE);
            CloseHandle(worker.value);
            worker.value = nullptr;
        }
    }
    int px(int n) const {
        return MulDiv(n, static_cast<int>(dpi), 96);
    }
    HWND control(const wchar_t* cls, const wchar_t* label, DWORD style, int id, int a, int b, int c,
                 int d, bool large = false) {
        DWORD ex = 0;
        HWND v = CreateWindowExW(ex, cls, label, WS_CHILD | WS_VISIBLE | style, px(a), px(b), px(c),
                                 px(d), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                 inst, nullptr);
        if (!v)
            throw 1;
        controls.push_back({v, a, b, c, d, large});
        if (wcscmp(cls, L"BUTTON") == 0 &&
            !SetWindowSubclass(v, fieldProc, 1, reinterpret_cast<DWORD_PTR>(this)))
            throw 1;
        return v;
    }
    HWND label(const wchar_t* value, int a, int b, int c, int d = 20, bool large = false) {
        return control(L"STATIC", value, SS_LEFT, 0, a, b, c, d, large);
    }
    HWND edit(int id, int a, int b, int c, bool numeric = true) {
        HWND v = control(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL | (numeric ? ES_NUMBER : 0), id,
                         a + 10, b + 6, c - 20, 19);
        SendMessageW(v, EM_SETLIMITTEXT, 11, 0);
        if (!SetWindowSubclass(v, LocalEditProc, 1, 0))
            throw 1;
        return v;
    }
    HWND combo(int id, int a, int b, int c, std::initializer_list<const wchar_t*> choices) {
        HWND v = control(L"COMBOBOX", L"",
                         WS_TABSTOP | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS |
                             WS_VSCROLL,
                         id, a, b, c, 240);
        if (!SetWindowSubclass(v, fieldProc, 1, reinterpret_cast<DWORD_PTR>(this)))
            throw 1;
        for (auto vstr : choices)
            SendMessageW(v, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(vstr));
        return v;
    }
    HWND btn(int id, const wchar_t* name, int a, int b, int c, int d = 32) {
        return control(L"BUTTON", name, WS_TABSTOP | BS_OWNERDRAW, id, a, b, c, d);
    }
    void initialize() {
        nativeDpi = dpiFor(hwnd);
        updateLayoutScale();
        path = configPath();
        auto lr = loadSettings(path, saved);
        loadWarning = (lr == LoadResult::Invalid || lr == LoadResult::Unavailable);
        hasSaved = lr == LoadResult::Ok;
        profiles = btn(ID_PROFILES, L"Profiles", 242, 12, 81, 30);
        options = btn(ID_OPTIONS, L"Options", 331, 12, 81, 30);
        speedTitle = label(L"Clicks per second", 18, 114, 252, 23, true);
        timing = btn(ID_TIMING, L"Custom interval", 282, 109, 130, 28);
        for (int i = 0; i < 5; ++i)
            btn(ID_PRESET + i, std::to_wstring(speeds[i]).c_str(), 18 + i * 80, 145, 74, 37);
        const wchar_t* names[] = {L"Hours", L"Minutes", L"Seconds", L"ms", L"Jitter ± ms"};
        for (int i = 0; i < 5; ++i)
            units[i] = label(names[i], 18 + 76 * i, 137, i == 4 ? 90 : 72);
        h = edit(ID_H, 18, 157, 70);
        m = edit(ID_M, 94, 157, 70);
        s = edit(ID_S, 170, 157, 70);
        ms = edit(ID_MS, 246, 157, 70);
        offset = edit(ID_OFFSET, 322, 157, 90);
        label(L"Mouse button", 18, 211, 105);
        btn(ID_MOUSE, L"Left", 126, 204, 92, 33);
        btn(ID_MOUSE + 1, L"Right", 223, 204, 92, 33);
        btn(ID_MOUSE + 2, L"Middle", 320, 204, 92, 33);
        label(L"Click type", 18, 253, 105);
        btn(ID_KIND, L"Single", 126, 246, 141, 33);
        btn(ID_KIND + 1, L"Double", 272, 246, 140, 33);
        label(L"Repeat", 18, 295, 105);
        btn(ID_MODE, L"Until stopped", 126, 288, 141, 33);
        btn(ID_MODE + 1, L"Set count", 272, 288, 140, 33);
        count = edit(ID_COUNT, 309, 289, 103);
        label(L"Position", 18, 337, 105);
        btn(ID_TARGET, L"Follow cursor", 126, 330, 141, 33);
        btn(ID_TARGET + 1, L"Fixed point", 272, 330, 140, 33);
        pick = btn(ID_PICK, L"Pick", 197, 330, 53, 33);
        xLabel = label(L"X", 257, 337, 14);
        x = edit(ID_X, 271, 331, 60, false);
        yLabel = label(L"Y", 338, 337, 14);
        y = edit(ID_Y, 352, 331, 60, false);
        label(L"Hotkey", 18, 385, 65);
        key = control(L"BUTTON", L"", WS_TABSTOP | BS_OWNERDRAW | BS_NOTIFY, ID_KEY, 85, 378, 124,
                      33);
        label(L"Delay", 240, 385, 61);
        delay = combo(ID_DELAY, 303, 379, 109, {L"Auto", L"Off", L"1 sec", L"3 sec", L"5 sec"});
        start = btn(ID_START, L"Start", 18, 426, 236, 40);
        stop = btn(ID_STOP, L"Stop", 262, 426, 150, 40);
        apply(saved);
        pin();
        cancel.value = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        emergencyRegistered =
            RegisterHotKey(hwnd, EMERGENCY_ID, MOD_NOREPEAT, clickory::kEmergencyKey) != FALSE;
        setHotkey(saved.modifiers, saved.key);
        if (!cancel) {
            detail = L"Unable to create cancellation event.";
            status = L"Unavailable";
        } else if (!emergencyRegistered) {
            detail = L"F8 is in use. Close the conflicting app, then restart.";
            status = L"Unavailable";
        } else if (!activeRegistered)
            detail = L"Start/stop hotkey unavailable. Choose a different key.";
        else if (loadWarning)
            detail = L"Settings unavailable or invalid; defaults restored.";
        else
            detail = L"Start waits 1 second. The hotkey starts immediately.";
        initializing = false;
        rebuildTheme();
        enableControls();
        fitWindow();
    }
    static void setNum(HWND v, int n) {
        SetWindowTextW(v, std::to_wstring(n).c_str());
    }
    static bool getNum(HWND v, int& n) {
        wchar_t b[24]{};
        int len = GetWindowTextW(v, b, 24);
        std::string str;
        for (int i = 0; i < len; ++i) {
            if (b[i] < 32 || b[i] > 126)
                return false;
            str += static_cast<char>(b[i]);
        }
        return clickory::parseInt(str, n);
    }
    static void select(HWND v, int n) {
        SendMessageW(v, CB_SETCURSEL, static_cast<WPARAM>(n), 0);
    }
    static int selected(HWND v) {
        return static_cast<int>(SendMessageW(v, CB_GETCURSEL, 0, 0));
    }
    void apply(const Settings& t) {
        custom = t.offset != 0;
        bool preset = false;
        for (int speed : speeds)
            if (clickory::interval(t) == 1000 / speed)
                preset = true;
        custom = custom || !preset;
        setNum(h, t.hours);
        setNum(m, t.minutes);
        setNum(s, t.seconds);
        setNum(ms, t.milliseconds);
        setNum(offset, t.offset);
        mouse = t.button;
        kind = t.doubleClick;
        mode = t.repeat;
        for (int i = 0; i < 5; ++i)
            if (delays[i] == t.delay)
                select(delay, i);
        setNum(count, t.count);
        target = t.fixed;
        setNum(x, t.x);
        setNum(y, t.y);
        SetWindowTextW(key, shortcutName(t.modifiers, t.key).c_str());
    }
    bool read(Settings& t, std::wstring& error, bool checkPosition) {
        t = saved;
        t.button = mouse;
        t.doubleClick = kind;
        t.repeat = mode;
        t.fixed = target;
        t.delay = delays[std::clamp(selected(delay), 0, 4)];
        if (activeRegistered) {
            t.modifiers = registeredMods;
            t.key = registeredKey;
        }
        t.dark = 1;
        if (!getNum(h, t.hours) || !getNum(m, t.minutes) || !getNum(s, t.seconds) ||
            !getNum(ms, t.milliseconds) || !getNum(offset, t.offset)) {
            error = L"Use whole numbers in the interval fields.";
            return false;
        }
        int n = 0;
        if (getNum(count, n) && n >= 1 && n <= clickory::kMaxRepeat)
            t.count = n;
        else if (t.repeat) {
            error = L"Repeat count must be between 1 and 1000000000.";
            return false;
        }
        if (getNum(x, n))
            t.x = n;
        else if (t.fixed) {
            error = L"Enter a whole number for X.";
            return false;
        }
        if (getNum(y, n))
            t.y = n;
        else if (t.fixed) {
            error = L"Enter a whole number for Y.";
            return false;
        }
        if (auto msg = clickory::validate(t)) {
            error = wide(msg);
            return false;
        }
        if (checkPosition && t.fixed && !monitorPoint(t.x, t.y)) {
            error = L"Fixed X/Y must be on a connected monitor.";
            return false;
        }
        return true;
    }
    bool setHotkey(int modifiers, int vk) {
        if (!clickory::validHotkey(modifiers, vk))
            return false;
        if (activeRegistered && registeredMods == modifiers && registeredKey == vk)
            return true;
        int nextId = activeId == HOTKEY_A ? HOTKEY_B : HOTKEY_A;
        if (!RegisterHotKey(hwnd, nextId, static_cast<UINT>(modifiers) | MOD_NOREPEAT,
                            static_cast<UINT>(vk)))
            return false;
        if (activeRegistered)
            UnregisterHotKey(hwnd, activeId);
        activeId = nextId;
        activeRegistered = true;
        registeredMods = modifiers;
        registeredKey = vk;
        return true;
    }
    void endBinding(const wchar_t* message) {
        binding = false;
        auto name = activeRegistered ? shortcutName(registeredMods, registeredKey)
                                     : shortcutName(saved.modifiers, saved.key);
        SetWindowTextW(key, name.c_str());
        detail = message;
        InvalidateRect(hwnd, nullptr, TRUE);
    }
    void capture(int vk) {
        if (clickory::modifierKey(vk))
            return;
        auto down = [](int v) { return (GetKeyState(v) & 0x8000) != 0; };
        int mods = (down(VK_CONTROL) ? MOD_CONTROL : 0) | (down(VK_MENU) ? MOD_ALT : 0) |
                   (down(VK_SHIFT) ? MOD_SHIFT : 0) |
                   (down(VK_LWIN) || down(VK_RWIN) ? MOD_WIN : 0);
        if (setHotkey(mods, vk)) {
            endBinding(L"Start/stop hotkey updated.");
            queueSave();
        } else {
            endBinding(L"Reserved or in use. Hotkey unchanged.");
        }
    }
    void save() {
        Settings t;
        std::wstring ignored;
        if (!read(t, ignored, false))
            return;
        if (hasSaved && clickory::serialize(t) == clickory::serialize(saved) && !loadWarning)
            return;
        if (saveSettings(path, t)) {
            saved = t;
            loadWarning = false;
            hasSaved = true;
        } else {
            loadWarning = true;
            detail = L"Settings could not be saved beside Clickory.exe.";
            InvalidateRect(hwnd, nullptr, FALSE);
        }
    }
    void queueSave() {
        if (!initializing)
            SetTimer(hwnd, SAVE_TIMER, 500, nullptr);
    }
    void pin() {
        SetWindowPos(hwnd, saved.pinned ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    bool trayIcon(DWORD operation) {
        NOTIFYICONDATAW data{};
        data.cbSize = sizeof(data);
        data.hWnd = hwnd;
        data.uID = 1;
        data.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        data.uCallbackMessage = WM_TRAY;
        data.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
        lstrcpynW(data.szTip, running ? L"Clickory active - F8 stops" : L"Clickory - Stopped", 128);
        return Shell_NotifyIconW(operation, &data) != FALSE;
    }
    void restore() {
        if (inTray)
            trayIcon(NIM_DELETE);
        inTray = false;
        ShowWindow(hwnd, SW_RESTORE);
        SetForegroundWindow(hwnd);
    }
    std::wstring slotPath(int slot) const {
        return path.empty() ? L""
                            : path.substr(0, path.size() - 4) + L".profile" +
                                  std::to_wstring(slot) + L".ini";
    }
    void profile(int slot, bool store) {
        if (slot < 1 || slot > 3 || running || picker)
            return;
        Settings t;
        if (store) {
            if (read(t, detail, false))
                detail = saveSettings(slotPath(slot), t) ? L"Saved profile " + std::to_wstring(slot)
                                                         : L"Could not save this profile.";
        } else if (loadSettings(slotPath(slot), t) != LoadResult::Ok) {
            detail = L"Profile empty or invalid.";
        } else if (!setHotkey(t.modifiers, t.key)) {
            detail = L"Profile hotkey unavailable. Settings unchanged.";
        } else {
            apply(t);
            enableControls();
            queueSave();
            detail = L"Loaded profile " + std::to_wstring(slot);
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }
    void checkUpdates() {
        if (updateThread || running || picker)
            return;
        detail = L"Checking GitHub and verifying the release in memory...";
        updateResult = std::make_shared<std::wstring>(L"Update check failed.");
        auto result = new std::shared_ptr<std::wstring>(updateResult);
        if (SetTimer(hwnd, UPDATE_TIMER, 150, nullptr))
            updateThread.value = reinterpret_cast<HANDLE>(
                _beginthreadex(nullptr, 0, updateEntry, result, 0, nullptr));
        if (!updateThread) {
            delete result;
            KillTimer(hwnd, UPDATE_TIMER);
            detail = L"Could not start the update check.";
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }
    std::array<std::wstring, 11> menuLabels;
    void drawMenu(const DRAWITEMSTRUCT& d) {
        if (d.itemID >= menuLabels.size())
            return;
        auto r = d.rcItem;
        auto dc = d.hDC;
        bool disabled = (d.itemState & (ODS_DISABLED | ODS_GRAYED)) != 0;
        bool selected = !disabled && (d.itemState & ODS_SELECTED);
        SetDCBrushColor(dc, selected ? RGB(25, 65, 123) : colors.surface);
        FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, disabled ? colors.muted : colors.ink);
        auto old = SelectObject(dc, font);
        r.left += px(11);
        if (d.itemState & ODS_CHECKED)
            DrawTextW(dc, L"\u2713", -1, &r, DT_SINGLELINE | DT_VCENTER);
        r.left += px(21);
        DrawTextW(dc, menuLabels[d.itemID].c_str(), -1, &r,
                  DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        SelectObject(dc, old);
    }
    void menu(bool slots) {
        if (menuOpen || picker || running)
            return;
        HMENU popup = CreatePopupMenu();
        if (!popup)
            return;
        MENUINFO info{};
        info.cbSize = sizeof(info);
        info.fMask = MIM_BACKGROUND;
        info.hbrBack = surface;
        SetMenuInfo(popup, &info);
        auto item = [&](UINT flags, UINT id, const wchar_t* name) {
            menuLabels[id] = name;
            AppendMenuW(popup, flags | MF_OWNERDRAW, id, nullptr);
        };
        if (slots) {
            for (int i = 1; i <= 3; ++i) {
                Settings t;
                bool ok = loadSettings(slotPath(i), t) == LoadResult::Ok;
                auto line = L"Load profile " + std::to_wstring(i) +
                            (ok ? L"   /   " + std::to_wstring(clickory::interval(t)) + L" ms"
                                : L"   (empty)");
                item(ok ? MF_STRING : MF_GRAYED, i, line.c_str());
            }
            AppendMenuW(popup, MF_SEPARATOR, 0, nullptr);
            for (int i = 1; i <= 3; ++i)
                item(MF_STRING, i + 3, (L"Save to profile " + std::to_wstring(i)).c_str());
        } else {
            item(saved.protect ? MF_CHECKED : MF_STRING, 10, L"Block clicks inside Clickory");
            item(saved.pinned ? MF_CHECKED : MF_STRING, 7, L"Always on top");
            item(saved.tray ? MF_CHECKED : MF_STRING, 8, L"Minimize to tray");
            AppendMenuW(popup, MF_SEPARATOR, 0, nullptr);
            item(updateThread ? MF_GRAYED : MF_STRING, 9, L"Check GitHub for updates...");
        }
        RECT r{};
        GetWindowRect(slots ? profiles : options, &r);
        menuOpen = true;
        int choice = TrackPopupMenu(popup, TPM_RETURNCMD | TPM_RIGHTALIGN | TPM_NONOTIFY, r.right,
                                    r.bottom, 0, hwnd, nullptr);
        DestroyMenu(popup);
        menuOpen = false;
        option(choice);
    }
    void option(int choice) {
        if (choice >= 1 && choice <= 6)
            profile((choice - 1) % 3 + 1, choice > 3);
        if (choice == 7 || choice == 8 || choice == 10) {
            if (choice == 7) {
                saved.pinned = !saved.pinned;
                pin();
            } else if (choice == 10) {
                saved.protect = !saved.protect;
                detail = saved.protect ? L"Clicking inside Clickory will stop the session."
                                       : L"Clicks inside Clickory are allowed.";
                InvalidateRect(hwnd, nullptr, FALSE);
            } else
                saved.tray = !saved.tray;
            hasSaved = false;
            queueSave();
        }
        if (choice == 9)
            checkUpdates();
    }
    bool chosen(int id) {
        if (id >= ID_PRESET && id < ID_PRESET + 5) {
            int a, b, c, d;
            return getNum(h, a) && getNum(m, b) && getNum(s, c) && getNum(ms, d) && !a && !b &&
                   c >= 0 && c <= 1 && d >= 0 && d < 1000 &&
                   c * 1000 + d == 1000 / speeds[id - ID_PRESET];
        }
        return id == ID_MOUSE + mouse || id == ID_KIND + kind || id == ID_MODE + mode ||
               id == ID_TARGET + target;
    }
    void segment(int id) {
        if (running || picker)
            return;
        if (id >= ID_PRESET && id < ID_PRESET + 5) {
            int period = 1000 / speeds[id - ID_PRESET];
            setNum(h, 0);
            setNum(m, 0);
            setNum(s, period / 1000);
            setNum(ms, period % 1000);
            custom = false;
            int jitter;
            if (!getNum(offset, jitter) || jitter >= period) {
                setNum(offset, 0);
                detail = L"Jitter reset to fit the new interval.";
            } else if (jitter > 0)
                detail = L"Random variation is on. Change it in Custom interval.";
            else
                detail = L"Speed set to " + std::to_wstring(speeds[id - ID_PRESET]) +
                         (kind ? L" double clicks per second." : L" clicks per second.");
        } else if (id >= ID_MOUSE && id < ID_KIND)
            mouse = id - ID_MOUSE;
        else if (id >= ID_KIND && id < ID_MODE)
            kind = id - ID_KIND;
        else if (id >= ID_MODE && id < ID_TARGET)
            mode = id - ID_MODE;
        else if (id >= ID_TARGET && id < ID_TARGET + 2)
            target = id - ID_TARGET;
        if (id == ID_TARGET)
            detail = L"Clicks follow the mouse pointer.";
        if (id == ID_MODE)
            detail = L"Clicking continues until you press Stop or F8.";
        if (id == ID_TARGET + 1)
            detail = L"Click Pick to choose a point, or enter X and Y.";
        if (id == ID_MODE + 1)
            detail = L"Enter the number of times to click.";
        if (id >= ID_MOUSE && id < ID_MODE)
            detail = kind ? L"Double sends two clicks per interval. CPS presets set intervals."
                          : L"Single sends one click per interval.";
        queueSave();
        enableControls();
    }
    void refresh() {
        if (!running)
            return;
        auto now = GetTickCount64(), n = static_cast<ULONGLONG>(total.load());
        if (!stopping && status == L"Starting" && now >= activeAt) {
            status = L"Running";
            detail = L"F8 stops clicking.";
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        if (now >= sampleTime + 1000) {
            cps = static_cast<unsigned>(((n - sampleClicks) * 1000 + (now - sampleTime) / 2) /
                                        (now - sampleTime));
            sampleTime = now;
            sampleClicks = n;
        } else if (now >= activeAt)
            return;
        if (inTray || IsIconic(hwnd))
            return;
        RECT strip{0, 0, px(CLIENT_W), px(104)};
        InvalidateRect(hwnd, &strip, FALSE);
    }
    void layoutChoices() {
        auto visible = [](HWND v, bool show) {
            if (((GetWindowLongW(v, GWL_STYLE) & WS_VISIBLE) != 0) != show)
                ShowWindow(v, show ? SW_SHOWNA : SW_HIDE);
        };
        for (int i = 0; i < 5; ++i) {
            visible(GetDlgItem(hwnd, ID_PRESET + i), !custom);
            visible(units[i], custom);
        }
        for (auto v : {h, m, s, ms, offset})
            visible(v, custom);
        bool matched = false;
        for (int i = 0; i < 5; ++i)
            matched = matched || chosen(ID_PRESET + i);
        SetWindowTextW(speedTitle, custom     ? L"Custom interval"
                                   : !matched ? L"Choose a preset"
                                   : kind     ? L"Double clicks per second"
                                              : L"Clicks per second");
        SetWindowTextW(timing, custom ? L"Speed presets" : L"Custom interval");
        visible(count, mode != 0);
        for (auto v : {pick, x, y, xLabel, yLabel})
            visible(v, target != 0);
        visible(GetDlgItem(hwnd, ID_TARGET + 1), !target);
        for (auto& c : controls) {
            int id = GetDlgCtrlID(c.hwnd);
            if (id == ID_TARGET || id == ID_MODE || id == ID_MODE + 1) {
                if (id == ID_TARGET) {
                    c.w = target ? 65 : 141;
                    SetWindowTextW(c.hwnd, target ? L"Cursor" : L"Follow cursor");
                } else if (id == ID_MODE)
                    c.w = mode ? 105 : 141;
                else {
                    c.x = mode ? 236 : 272;
                    c.w = mode ? 68 : 140;
                    SetWindowTextW(c.hwnd, mode ? L"Count" : L"Set count");
                }
                MoveWindow(c.hwnd, px(c.x), px(c.y), px(c.w), px(c.h), TRUE);
            }
        }
    }
    void enableControls() {
        layoutChoices();
        if (inTray)
            trayIcon(NIM_MODIFY);
        const bool idle = !running && !picker;
        for (auto& c : controls) {
            int id = GetDlgCtrlID(c.hwnd);
            if (id && id != ID_START && id != ID_STOP)
                EnableWindow(c.hwnd, idle);
            if (id >= ID_PRESET)
                InvalidateRect(c.hwnd, nullptr, FALSE);
        }
        EnableWindow(count, idle && mode);
        EnableWindow(x, idle && target);
        EnableWindow(y, idle && target);
        EnableWindow(start, idle && cancel && emergencyRegistered && activeRegistered);
        EnableWindow(stop, running && !stopping);
        InvalidateRect(hwnd, nullptr, TRUE);
    }
    void updateLayoutScale() {
        dpi = nativeDpi;
        MONITORINFO mi{sizeof(mi), {}, {}, 0};
        if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi)) {
            RECT border{};
            adjustForDpi(border, static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE)),
                         static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE)), nativeDpi);
            int usableW = mi.rcWork.right - mi.rcWork.left - (border.right - border.left);
            int usableH = mi.rcWork.bottom - mi.rcWork.top - (border.bottom - border.top);
            int fit = std::min(MulDiv(usableW, 96, CLIENT_W), MulDiv(usableH, 96, CLIENT_H));
            if (fit > 0)
                dpi = std::min(dpi, static_cast<UINT>(fit));
            dpi = std::max<UINT>(dpi, 64);
        }
    }
    void fitWindow() {
        RECT r{0, 0, px(CLIENT_W), px(CLIENT_H)};
        adjustForDpi(r, static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE)),
                     static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE)), nativeDpi);
        RECT current{};
        GetWindowRect(hwnd, &current);
        MONITORINFO mi{sizeof(mi), {}, {}, 0};
        int width = r.right - r.left, height = r.bottom - r.top;
        int left = current.left, top = current.top;
        if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi)) {
            left = std::clamp(current.left, mi.rcWork.left,
                              std::max(mi.rcWork.left, mi.rcWork.right - width));
            top = std::clamp(current.top, mi.rcWork.top,
                             std::max(mi.rcWork.top, mi.rcWork.bottom - height));
        }
        SetWindowPos(hwnd, nullptr, left, top, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    void rebuildTheme() {
        BOOL dark = TRUE;
        if (FAILED(DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark))))
            DwmSetWindowAttribute(hwnd, 19, &dark, sizeof(dark));
        COLORREF caption = colors.background;
        DwmSetWindowAttribute(hwnd, 35, &caption, sizeof(caption));
        HBRUSH oldBg = bg, oldSurface = surface;
        HFONT oldFont = font, oldTitle = titleFont;
        bg = CreateSolidBrush(colors.background);
        surface = CreateSolidBrush(colors.surface);
        font = CreateFontW(-px(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH, L"Segoe UI");
        if (metricFont)
            DeleteObject(metricFont);
        metricFont = CreateFontW(-px(24), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        titleFont = CreateFontW(-px(16), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                DEFAULT_PITCH, L"Segoe UI");
        for (auto& c : controls) {
            SendMessageW(c.hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(c.large ? titleFont : font),
                         TRUE);
            wchar_t name[24]{};
            GetClassNameW(c.hwnd, name, 24);
            if (_wcsicmp(name, L"Edit") == 0 || _wcsicmp(name, L"ComboBox") == 0)
                SetWindowTheme(c.hwnd, L"", nullptr);
            if (_wcsicmp(name, L"ComboBox") == 0) {
                SendMessageW(c.hwnd, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), px(26));
                SendMessageW(c.hwnd, CB_SETITEMHEIGHT, 0, px(26));
            }
            MoveWindow(c.hwnd, px(c.x), px(c.y), px(c.w), px(c.h), TRUE);
        }
        if (oldBg)
            DeleteObject(oldBg);
        if (oldSurface)
            DeleteObject(oldSurface);
        if (oldFont)
            DeleteObject(oldFont);
        if (oldTitle)
            DeleteObject(oldTitle);
        InvalidateRect(hwnd, nullptr, TRUE);
    }
    void begin(bool buttonStart) {
        if (running || picker || menuOpen || binding || !cancel || !emergencyRegistered)
            return;
        Settings t;
        std::wstring error;
        if (!read(t, error, true)) {
            if (!custom) {
                bool matched = false;
                for (int i = 0; i < 5; ++i)
                    matched = matched || chosen(ID_PRESET + i);
                if (!matched) {
                    custom = true;
                    layoutChoices();
                }
            }
            detail = error;
            InvalidateRect(hwnd, nullptr, FALSE);
            return;
        }
        if (!setHotkey(t.modifiers, t.key)) {
            detail = L"Select an available start/stop hotkey.";
            InvalidateRect(hwnd, nullptr, FALSE);
            return;
        }
        save();
        if (!ResetEvent(cancel.value)) {
            detail = L"Cancellation event failed. Restart Clickory.";
            InvalidateRect(hwnd, nullptr, FALSE);
            return;
        }
        running = true;
        stopping = false;
        const int grace = t.delay < 0 ? (buttonStart ? 1000 : 0) : t.delay * 1000;
        total = 0;
        cps = 0;
        sampleClicks = 0;
        sampleTime = activeAt = GetTickCount64() + grace;
        status = grace ? L"Starting" : L"Running";
        detail = grace ? L"Move to your target. F8 cancels." : L"F8 stops clicking.";
        SetTimer(hwnd, LIVE_TIMER, 100, nullptr);
        enableControls();
        try {
            // Immutable settings snapshot; only UI thread owns both handles.
            auto args =
                std::make_unique<WorkerArgs>(WorkerArgs{t, cancel.value, hwnd, grace, &total});
            WorkerArgs* raw = args.release();
            auto thread = _beginthreadex(nullptr, 0, workerEntry, raw, 0, nullptr);
            if (!thread) {
                delete raw;
                throw 1;
            }
            worker.value = reinterpret_cast<HANDLE>(thread);
        } catch (...) {
            KillTimer(hwnd, LIVE_TIMER);
            running = false;
            status = L"Stopped";
            detail = L"Unable to start the click worker.";
            enableControls();
        }
    }
    void requestStop() {
        if (!running || stopping)
            return;
        stopping = true;
        status = L"Stopping";
        detail = L"Cancelling click worker.";
        SetEvent(cancel.value);
        enableControls();
    }
    void finished(Result result) {
        joinWorker();
        KillTimer(hwnd, LIVE_TIMER);
        cps = 0;
        running = false;
        stopping = false;
        status = L"Stopped";
        switch (result) {
        case Result::Completed:
            detail = L"Requested clicks completed.";
            break;
        case Result::Stopped:
            detail = L"Stopped safely.";
            break;
        case Result::SelfTarget:
            detail = L"Unsafe target. Move outside Clickory or change the target.";
            break;
        case Result::InputBlocked:
            detail = L"Windows blocked input. Elevated apps may reject Clickory.";
            break;
        case Result::PositionUnavailable:
            detail = L"Fixed position is no longer on a connected monitor.";
            break;
        case Result::TimerFailed:
            detail = L"Windows timer failed. Clicking stopped.";
            break;
        case Result::InvalidSettings:
            detail = L"Invalid settings. Clicking stopped.";
            break;
        }
        if (loadWarning)
            detail += L" Settings not saved.";
        enableControls();
    }
    void toggle() {
        if (running)
            requestStop();
        else if (!picker)
            begin(false);
    }
    void pickPosition();
    void completePick(bool accepted) {
        picker = nullptr;
        if (accepted) {
            setNum(x, picked.x);
            setNum(y, picked.y);
            target = 1;
            queueSave();
        }
        ShowWindow(hwnd, SW_SHOW);
        SetForegroundWindow(hwnd);
        detail = accepted ? L"Fixed position selected." : L"Position picker cancelled.";
        enableControls();
    }
    void paint() {
        PAINTSTRUCT ps{};
        HDC screen = BeginPaint(hwnd, &ps);
        RECT client{};
        GetClientRect(hwnd, &client);
        HDC buffer = CreateCompatibleDC(screen);
        HBITMAP image =
            buffer ? CreateCompatibleBitmap(screen, client.right, client.bottom) : nullptr;
        HGDIOBJ previous = image ? SelectObject(buffer, image) : nullptr;
        HDC dc = previous ? buffer : screen;
        FillRect(dc, &client, bg ? bg : reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1));
        auto oldFont = SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        for (const auto& c : controls) {
            int id = GetDlgCtrlID(c.hwnd);
            if (!(GetWindowLongW(c.hwnd, GWL_STYLE) & WS_VISIBLE))
                continue;
            if ((id >= ID_H && id <= ID_OFFSET) || id == ID_COUNT || id == ID_X || id == ID_Y) {
                RECT box{px(c.x - 10), px(c.y - 6), px(c.x - 10) + px(c.w + 20),
                         px(c.y - 6) + px(31)};
                panel(dc, box, px(7), colors.background, colors.surface,
                      GetFocus() == c.hwnd ? colors.accent : colors.border);
            }
        }
        drawHeader(dc);
        SetTextColor(dc, colors.muted);
        RECT info{px(18), px(472), px(412), px(510)};
        DrawTextW(dc, detail.c_str(), -1, &info, DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(dc, oldFont);
        if (previous) {
            BitBlt(screen, 0, 0, client.right, client.bottom, buffer, 0, 0, SRCCOPY);
            SelectObject(buffer, previous);
        }
        if (image)
            DeleteObject(image);
        if (buffer)
            DeleteDC(buffer);
        EndPaint(hwnd, &ps);
    }
    void drawHeader(HDC dc) {
        const auto now = GetTickCount64();
        bool waiting = running && !stopping && now < activeAt;
        auto tone = waiting                                ? RGB(255, 191, 69)
                    : stopping || status == L"Unavailable" ? colors.danger
                    : running                              ? colors.status
                                                           : colors.muted;
        auto text = [&](int a, int b, int w, int hgt, const std::wstring& str, COLORREF color,
                        HFONT face, UINT align = DT_LEFT) {
            auto old = SelectObject(dc, face);
            SetTextColor(dc, color);
            RECT r{px(a), px(b), px(a + w), px(b + hgt)};
            DrawTextW(dc, str.c_str(), -1, &r,
                      DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS | align);
            SelectObject(dc, old);
        };
        text(18, 6, 212, 42, L"Clickory", colors.ink, metricFont);
        const auto slate = RGB(21, 31, 46);
        panel(dc, {px(18), px(54), px(412), px(100)}, px(10), colors.background, slate,
              RGB(34, 49, 71));
        panel(dc, {px(32), px(73), px(40), px(81)}, px(4), slate, tone, tone);
        auto state = waiting
                         ? L"Starts in " + std::to_wstring((activeAt - now + 999) / 1000) + L" s"
                     : running && !stopping ? std::wstring(L"Running")
                                            : status;
        text(49, 54, 112, 46, state, tone, titleFont);
        text(164, 54, 100, 46, std::to_wstring(cps) + L" CPS", colors.ink, titleFont, DT_CENTER);
        text(273, 54, 126, 46, std::to_wstring(total.load()) + L" clicks", colors.ink, titleFont,
             DT_RIGHT);
        SetDCBrushColor(dc, RGB(48, 64, 85));
        for (int col : {160, 268}) {
            RECT rule{px(col), px(67), px(col) + 1, px(87)};
            FillRect(dc, &rule, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        }
        SetDCBrushColor(dc, colors.border);
        RECT rule{px(18), px(195), px(412), px(195) + 1};
        FillRect(dc, &rule, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }
    static LRESULT CALLBACK fieldProc(HWND v, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id,
                                      DWORD_PTR data) {
        auto& app = *reinterpret_cast<App*>(data);
        int controlId = GetDlgCtrlID(v);
        bool comboBox = controlId == ID_DELAY;
        if (msg == WM_MOUSEMOVE && app.hovered != v) {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, v, 0};
            if (TrackMouseEvent(&track)) {
                app.hovered = v;
                InvalidateRect(v, nullptr, FALSE);
            }
        }
        if (msg == WM_MOUSELEAVE && app.hovered == v) {
            app.hovered = nullptr;
            InvalidateRect(v, nullptr, FALSE);
        }
        if (comboBox && msg == WM_ERASEBKGND)
            return 1;
        if (comboBox && (msg == WM_PAINT || msg == WM_PRINTCLIENT)) {
            PAINTSTRUCT ps{};
            HDC dc = msg == WM_PAINT ? BeginPaint(v, &ps) : reinterpret_cast<HDC>(wp);
            RECT r{};
            GetClientRect(v, &r);
            app.drawField(dc, v, r, false, false);
            if (msg == WM_PAINT)
                EndPaint(v, &ps);
            return 0;
        }
        if (msg == WM_NCDESTROY)
            RemoveWindowSubclass(v, fieldProc, id);
        auto result = DefSubclassProc(v, msg, wp, lp);
        if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS || msg == CB_SETCURSEL || msg == WM_ENABLE ||
            msg == WM_KEYDOWN || msg == WM_MOUSEWHEEL)
            InvalidateRect(v, nullptr, FALSE);
        return result;
    }
    void drawCombo(const DRAWITEMSTRUCT& d) {
        if (d.itemState & ODS_COMBOBOXEDIT)
            return;
        const bool disabled = (d.itemState & ODS_DISABLED) != 0,
                   highlight = (d.itemState & ODS_SELECTED) != 0 && !disabled;
        HBRUSH b = CreateSolidBrush(highlight ? colors.accent : colors.surface);
        FillRect(d.hDC, &d.rcItem, b);
        DeleteObject(b);
        auto old = SelectObject(d.hDC, font);
        SetBkMode(d.hDC, TRANSPARENT);
        SetTextColor(d.hDC, highlight ? colors.accentText : disabled ? colors.muted : colors.ink);
        if (d.itemID != static_cast<UINT>(-1)) {
            wchar_t name[80]{};
            LRESULT len = SendMessageW(d.hwndItem, CB_GETLBTEXTLEN, d.itemID, 0);
            if (len >= 0 && len < 80) {
                SendMessageW(d.hwndItem, CB_GETLBTEXT, d.itemID, reinterpret_cast<LPARAM>(name));
                RECT r = d.rcItem;
                r.left += px(5);
                r.right -= px(2);
                DrawTextW(d.hDC, name, -1, &r,
                          DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
            }
        }
        if (d.itemState & ODS_FOCUS) {
            RECT r = d.rcItem;
            InflateRect(&r, -1, -1);
            DrawFocusRect(d.hDC, &r);
        }
        SelectObject(d.hDC, old);
    }
    void drawButton(const DRAWITEMSTRUCT& d) {
        drawField(d.hDC, d.hwndItem, d.rcItem, true, (d.itemState & ODS_SELECTED) != 0);
    }
    void drawField(HDC dc, HWND v, RECT r, bool isButton, bool pressed) {
        bool enabled = IsWindowEnabled(v);
        bool active = chosen(GetDlgCtrlID(v));
        bool primary = v == start && enabled;
        COLORREF fill = primary                ? colors.accent
                        : v == stop && enabled ? RGB(135, 38, 53)
                                               : colors.surface;
        COLORREF edge = GetFocus() == v ? RGB(120, 179, 255)
                        : primary       ? RGB(99, 161, 255)
                                        : colors.border;
        if (active) {
            fill = RGB(23, 58, 110);
            if (GetFocus() != v)
                edge = RGB(45, 115, 208);
        }
        if (enabled && (pressed || hovered == v)) {
            fill = mix(fill, colors.ink, pressed ? .17 : .075);
            edge = mix(edge, colors.ink, .2);
        }
        panel(dc, r, px(7), colors.background, fill, edge);
        auto old = SelectObject(dc, isButton && (v == start || v == stop) ? titleFont : font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, !enabled                               ? RGB(130, 138, 152)
                         : v == key || v == pick || v == timing ? RGB(140, 191, 255)
                                                                : colors.ink);
        wchar_t text[100]{};
        GetWindowTextW(v, text, 100);
        if (v == stop) {
            int mid = r.right / 2;
            RECT cap{mid + px(7), px(7), mid + px(46), r.bottom - px(7)};
            panel(dc, cap, px(4), fill, RGB(44, 48, 56), RGB(71, 78, 91));
            SelectObject(dc, font);
            SetTextColor(dc, colors.ink);
            DrawTextW(dc, L"F8", -1, &cap, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
            SelectObject(dc, titleFont);
            r.right -= px(48);
        }
        if (v == key && !binding) {
            SIZE size{};
            GetTextExtentPoint32W(dc, text, lstrlenW(text), &size);
            int mid = r.right / 2, half = std::min(int(size.cx / 2) + px(10), mid - px(3));
            panel(dc, {mid - half, px(3), mid + half, r.bottom - px(3)}, px(4), fill,
                  RGB(44, 48, 56), RGB(71, 78, 91));
            r.left += px(5);
            r.right -= px(5);
        }
        if (!isButton) {
            int a = r.right - px(16), b = r.bottom / 2;
            auto pen = CreatePen(PS_SOLID, px(2), colors.muted);
            auto previous = SelectObject(dc, pen);
            MoveToEx(dc, a - px(4), b - px(2), nullptr);
            LineTo(dc, a, b + px(2));
            LineTo(dc, a + px(4), b - px(2));
            SelectObject(dc, previous);
            DeleteObject(pen);
            r.left += px(10);
            r.right -= px(28);
        }
        DrawTextW(dc, text, -1, &r,
                  (isButton ? DT_CENTER : DT_LEFT) | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX |
                      DT_END_ELLIPSIS);
        SelectObject(dc, old);
    }
};
LRESULT CALLBACK PickerProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_NCCREATE: {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return TRUE;
    }
    case WM_SETCURSOR:
        SetCursor(LoadCursorW(nullptr, IDC_CROSS));
        return TRUE;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);
        RECT r{};
        GetClientRect(hwnd, &r);
        FillRect(dc, &r, reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONUP:
        if (app && GetCursorPos(&app->picked) && monitorPoint(app->picked.x, app->picked.y)) {
            DestroyWindow(hwnd);
            PostMessageW(app->hwnd, WM_PICKED, TRUE, 0);
        }
        return 0;
    case WM_KEYDOWN:
        if (wp != VK_ESCAPE)
            break;
        [[fallthrough]];
    case WM_RBUTTONUP:
    case WM_CLOSE:
        if (app) {
            DestroyWindow(hwnd);
            PostMessageW(app->hwnd, WM_PICKED, FALSE, 0);
        }
        return 0;
    case WM_DISPLAYCHANGE:
        if (app) {
            DestroyWindow(hwnd);
            PostMessageW(app->hwnd, WM_PICKED, FALSE, 0);
        }
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
void App::pickPosition() {
    if (running || picker)
        return;
    const int left = GetSystemMetrics(SM_XVIRTUALSCREEN), top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int width = GetSystemMetrics(SM_CXVIRTUALSCREEN),
              height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (width <= 0 || height <= 0)
        return;
    // A translucent, topmost native window captures one explicit click, without any hook.
    picker = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, kPickerClass,
                             L"Clickory - Pick position", WS_POPUP, left, top, width, height,
                             nullptr, nullptr, inst, this);
    if (!picker) {
        detail = L"Could not open the position picker.";
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    if (!SetLayeredWindowAttributes(picker, 0, 45, LWA_ALPHA)) {
        DestroyWindow(picker);
        picker = nullptr;
        detail = L"Could not activate position picker.";
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    ShowWindow(hwnd, SW_HIDE);
    ShowWindow(picker, SW_SHOW);
    SetForegroundWindow(picker);
    SetFocus(picker);
    enableControls();
}

LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        app = static_cast<App*>(cs->lpCreateParams);
        app->hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
        return TRUE;
    }
    if (!app)
        return DefWindowProcW(hwnd, msg, wp, lp);
    if (msg && msg == app->taskbar && app->inTray) {
        if (!app->trayIcon(NIM_ADD))
            app->restore();
        return 0;
    }
    switch (msg) {
    case WM_SIZE:
        if (wp == SIZE_MINIMIZED && app->saved.tray && !app->inTray && app->trayIcon(NIM_ADD)) {
            app->inTray = true;
            ShowWindow(hwnd, SW_HIDE);
        }
        return 0;
    case WM_TRAY:
        if (lp == WM_LBUTTONUP || lp == WM_RBUTTONUP)
            app->restore();
        return 0;
    case WM_CREATE:
        try {
            app->initialize();
        } catch (...) {
            return -1;
        }
        return 0;
    case WM_COMMAND: {
        if (app->initializing)
            return 0;
        const int id = LOWORD(wp), code = HIWORD(wp);
        if (id == ID_KEY && !app->running && !app->picker) {
            if (app->binding && (code == BN_KILLFOCUS || code == BN_CLICKED))
                app->endBinding(L"Hotkey unchanged.");
            else if (code == BN_CLICKED) {
                SetFocus(app->key);
                app->binding = true;
                SetWindowTextW(app->key, L"Press a key...");
                app->detail = L"Press a shortcut or click the button again to cancel.";
                InvalidateRect(hwnd, nullptr, TRUE);
            }
            return 0;
        }
        if (code == BN_CLICKED) {
            if (id == ID_TIMING && !app->running && !app->picker) {
                app->custom = !app->custom;
                app->detail = app->custom
                                  ? L"Set the time between clicks. Jitter adds random variation."
                                  : L"Choose a speed to replace the custom interval.";
                app->enableControls();
            } else if (id == ID_PROFILES || id == ID_OPTIONS)
                app->menu(id == ID_PROFILES);
            else if (id >= ID_PRESET && id < ID_TARGET + 2) {
                app->segment(id);
                if (id == ID_TARGET + 1)
                    SetFocus(app->pick);
                if (id == ID_MODE + 1) {
                    SetFocus(app->count);
                    SendMessageW(app->count, EM_SETSEL, 0, -1);
                }
            } else if (id == ID_START)
                app->begin(true);
            else if (id == ID_STOP)
                app->requestStop();
            else if (id == ID_PICK)
                app->pickPosition();
        }
        if (!app->running && !app->picker) {
            if (code == EN_SETFOCUS || code == EN_KILLFOCUS)
                InvalidateRect(hwnd, nullptr, FALSE);
            if (code == CBN_SELCHANGE || code == CBN_CLOSEUP) {
                InvalidateRect(reinterpret_cast<HWND>(lp), nullptr, FALSE);
                if (id == ID_DELAY) {
                    app->detail = app->selected(app->delay) == 0
                                      ? L"Start waits 1 second. The hotkey starts immediately."
                                      : L"Countdown applies to both Start and the hotkey.";
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                app->queueSave();
            }
            if (code == EN_CHANGE) {
                if (id >= ID_H && id <= ID_MS)
                    for (int i = 0; i < 5; ++i) {
                        HWND preset = GetDlgItem(hwnd, ID_PRESET + i);
                        if (preset)
                            InvalidateRect(preset, nullptr, FALSE);
                    }
                app->queueSave();
            }
        }
        return 0;
    }
    case WM_TIMER:
        if (wp == UPDATE_TIMER && app->updateThread &&
            WaitForSingleObject(app->updateThread.value, 0) == WAIT_OBJECT_0) {
            KillTimer(hwnd, UPDATE_TIMER);
            CloseHandle(app->updateThread.value);
            app->updateThread.value = nullptr;
            app->detail = *app->updateResult;
            app->updateResult.reset();
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        if (wp == LIVE_TIMER)
            app->refresh();
        if (wp == SAVE_TIMER) {
            KillTimer(hwnd, SAVE_TIMER);
            if (!app->running)
                app->save();
        }
        return 0;
    case WM_HOTKEY:
        if (app->binding) {
            app->endBinding(wp == EMERGENCY_ID ? L"F8 is reserved for emergency stop."
                                               : L"Hotkey unchanged.");
            return 0;
        }
        if (wp == EMERGENCY_ID) {
            if (app->menuOpen)
                EndMenu();
            app->requestStop();
            if (app->picker)
                SendMessageW(app->picker, WM_CLOSE, 0, 0);
        } else if (app->activeRegistered && wp == static_cast<WPARAM>(app->activeId))
            app->toggle();
        return 0;
    case WM_DONE:
        app->finished(static_cast<Result>(wp));
        return 0;
    case WM_PICKED:
        app->completePick(wp != 0);
        return 0;
    case WM_DPICHANGED: {
        app->nativeDpi = HIWORD(wp);
        auto r = reinterpret_cast<RECT*>(lp);
        SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        if (!app->initializing) {
            app->updateLayoutScale();
            app->rebuildTheme();
            app->fitWindow();
        }
        return 0;
    }
    case WM_MEASUREITEM:
        if (lp) {
            auto* d = reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
            if (d->CtlType == ODT_MENU) {
                d->itemWidth = app->px(238);
                d->itemHeight = app->px(33);
                return TRUE;
            }
            if (d->CtlType == ODT_COMBOBOX) {
                d->itemHeight = app->px(21);
                return TRUE;
            }
        }
        break;
    case WM_DRAWITEM:
        if (lp) {
            auto& d = *reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            if (d.CtlType == ODT_MENU)
                app->drawMenu(d);
            else if (d.CtlType == ODT_COMBOBOX)
                app->drawCombo(d);
            else if (d.CtlType == ODT_BUTTON)
                app->drawButton(d);
            else
                break;
            return TRUE;
        }
        break;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX: {
        HDC dc = reinterpret_cast<HDC>(wp);
        HWND child = reinterpret_cast<HWND>(lp);
        wchar_t cls[20]{};
        GetClassNameW(child, cls, 20);
        bool editOrList = msg != WM_CTLCOLORSTATIC || _wcsicmp(cls, L"Edit") == 0;
        SetTextColor(dc, !IsWindowEnabled(child) ? RGB(130, 138, 152)
                         : editOrList || reinterpret_cast<HFONT>(SendMessageW(child, WM_GETFONT, 0,
                                                                              0)) == app->titleFont
                             ? app->colors.ink
                             : app->colors.muted);
        SetBkColor(dc, editOrList ? app->colors.surface : app->colors.background);
        HBRUSH b = editOrList ? app->surface : app->bg;
        if (b)
            return reinterpret_cast<LRESULT>(b);
        break;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        app->paint();
        return 0;
    case WM_CLOSE:
        if (app->inTray)
            app->trayIcon(NIM_DELETE);
        KillTimer(hwnd, SAVE_TIMER);
        if (app->picker) {
            DestroyWindow(app->picker);
            app->picker = nullptr;
        }
        if (app->cancel)
            SetEvent(app->cancel.value);
        app->joinWorker();
        app->save();
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (app->cancel)
            SetEvent(app->cancel.value);
        app->joinWorker();
        if (app->emergencyRegistered)
            UnregisterHotKey(hwnd, EMERGENCY_ID);
        if (app->activeRegistered)
            UnregisterHotKey(hwnd, app->activeId);
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
} // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int show) {
    // Session-local kernel object prevents duplicate instances and click workers.
    Handle mutex(CreateMutexW(nullptr, FALSE, L"Local\\Clickory.1.SingleInstance"));
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        MessageBoxW(nullptr, L"Clickory is already running, or could not start a single instance.",
                    L"Clickory", MB_OK | MB_ICONINFORMATION);
        return 1;
    }
    INITCOMMONCONTROLSEX ic{sizeof(ic), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&ic);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.hInstance = inst;
    wc.lpfnWndProc = MainProc;
    wc.lpszClassName = kClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hIconSm = wc.hIcon;
    if (!RegisterClassExW(&wc))
        return 1;
    WNDCLASSEXW pc{};
    pc.cbSize = sizeof(pc);
    pc.hInstance = inst;
    pc.lpfnWndProc = PickerProc;
    pc.lpszClassName = kPickerClass;
    pc.hCursor = LoadCursorW(nullptr, IDC_CROSS);
    if (!RegisterClassExW(&pc))
        return 1;
    App app(inst);
    HWND hwnd = CreateWindowExW(
        0, kClass, L"Clickory",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN, CW_USEDEFAULT,
        CW_USEDEFAULT, CLIENT_W, CLIENT_H, nullptr, nullptr, inst, &app);
    if (!hwnd) {
        MessageBoxW(nullptr, L"Clickory could not create its window.", L"Clickory",
                    MB_OK | MB_ICONERROR);
        return 1;
    }
    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);
    MSG msg{};
    BOOL result = 0;
    while ((result = GetMessageW(&msg, nullptr, 0, 0)) > 0) {
        if (app.binding && msg.hwnd == app.key &&
            (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN)) {
            if (!(msg.lParam & (1LL << 30)))
                app.capture(static_cast<int>(msg.wParam));
            continue;
        }
        if (!app.picker && IsDialogMessageW(hwnd, &msg))
            continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return result < 0 ? 1 : static_cast<int>(msg.wParam);
}
