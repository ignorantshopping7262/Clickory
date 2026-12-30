#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <uxtheme.h>
#include <dwmapi.h>
#include <array>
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
constexpr int CLIENT_W = 464, CLIENT_H = 581;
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
    ID_STOP
};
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
Result inject(const Settings& s) {
    InputBatch b;
    auto result = makeBatch(s, b);
    if (result != Result::Completed)
        return result;
    // Send balanced down/up events as a single input batch. If partially accepted,
    // a final best-effort release prevents leaving an injected button depressed.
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
Result waitInterval(HANDLE stop, HANDLE timer, std::int64_t ms) {
    LARGE_INTEGER due{};
    due.QuadPart = -ms * 10000LL;
    if (!SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE))
        return Result::TimerFailed;
    HANDLE handles[] = {stop, timer};
    DWORD w = WaitForMultipleObjects(2, handles, FALSE, INFINITE);
    return w == WAIT_OBJECT_0       ? Result::Stopped
           : w == WAIT_OBJECT_0 + 1 ? Result::Completed
                                    : Result::TimerFailed;
}
using ClickFunction = Result (*)(const Settings&);
Result runClicks(const Settings& s, HANDLE stop, int grace, ClickFunction click = inject) {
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
    return clickory::runSequence(
        s, grace, [&](std::int64_t ms) { return waitInterval(stop, timer.value, ms); },
        [&] { return WaitForSingleObject(stop, 0) != WAIT_TIMEOUT; }, click, jitter);
}

struct WorkerArgs {
    Settings config;
    HANDLE cancel;
    HWND destination;
    int grace;
};
unsigned __stdcall workerEntry(void* raw) {
    std::unique_ptr<WorkerArgs> args(static_cast<WorkerArgs*>(raw));
    auto result = runClicks(args->config, args->cancel, args->grace);
    PostMessageW(args->destination, WM_DONE, static_cast<WPARAM>(result), 0);
    return 0;
}
struct Colors {
    COLORREF background, surface, ink, muted, border, accent, accentText, status, danger;
};
Colors palette() {
    return {RGB(24, 27, 33),    RGB(35, 40, 49),    RGB(235, 240, 246),
            RGB(163, 174, 189), RGB(65, 74, 87),    RGB(80, 145, 250),
            RGB(12, 21, 34),    RGB(100, 211, 154), RGB(255, 135, 135)};
}
std::wstring shortcutName(int mods, int vk) {
    std::wstring name;
    if (mods & MOD_CONTROL) name += L"Ctrl + ";
    if (mods & MOD_ALT) name += L"Alt + ";
    if (mods & MOD_SHIFT) name += L"Shift + ";
    if (mods & MOD_WIN) name += L"Win + ";
    if (vk >= VK_F1 && vk <= VK_F24)
        return name + L"F" + std::to_wstring(vk - VK_F1 + 1);
    UINT scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC_EX);
    LONG bits = static_cast<LONG>((scan & 255) << 16);
    if ((scan >> 8) == 0xE0) bits |= 1 << 24;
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
    HFONT font = nullptr, titleFont = nullptr;
    UINT dpi = 96, nativeDpi = 96;
    std::vector<Control> controls;
    HWND h{}, m{}, s{}, ms{}, offset{}, button{}, type{}, repeat{}, count{}, position{}, x{}, y{},
        pick{}, key{}, start{}, stop{};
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
        DWORD ex = wcscmp(cls, L"EDIT") == 0 ? WS_EX_CLIENTEDGE : 0;
        HWND v = CreateWindowExW(ex, cls, label, WS_CHILD | WS_VISIBLE | style, px(a), px(b), px(c),
                                 px(d), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                 inst, nullptr);
        if (!v)
            throw 1;
        controls.push_back({v, a, b, c, d, large});
        return v;
    }
    HWND label(const wchar_t* value, int a, int b, int c, int d = 20, bool large = false) {
        return control(L"STATIC", value, SS_LEFT, 0, a, b, c, d, large);
    }
    HWND edit(int id, int a, int b, int c, bool numeric = true) {
        HWND v = control(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL | (numeric ? ES_NUMBER : 0), id,
                         a, b, c, 27);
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
        label(L"Clickory", 20, 13, 220, 32, true);
        label(L"Mouse auto-clicker", 20, 44, 280, 20);
        label(L"Click interval", 20, 78, 420, 23, true);
        label(L"Hours", 20, 106, 94);
        label(L"Minutes", 128, 106, 94);
        label(L"Seconds", 236, 106, 94);
        label(L"Milliseconds", 344, 106, 100);
        h = edit(ID_H, 20, 127, 100);
        m = edit(ID_M, 128, 127, 100);
        s = edit(ID_S, 236, 127, 100);
        ms = edit(ID_MS, 344, 127, 100);
        label(L"Random offset (± ms, 0 = off)", 20, 165, 286);
        offset = edit(ID_OFFSET, 330, 160, 114);
        label(L"Mouse action", 20, 202, 420, 24, true);
        label(L"Button", 20, 231, 205);
        label(L"Click type", 237, 231, 207);
        button = combo(ID_BUTTON, 20, 251, 207, {L"Left", L"Right", L"Middle"});
        type = combo(ID_TYPE, 237, 251, 207, {L"Single", L"Double"});
        label(L"Repeat", 20, 291, 205);
        repeat = combo(ID_REPEAT, 20, 312, 207, {L"Until stopped", L"Specified count"});
        label(L"Count", 237, 291, 207);
        count = edit(ID_COUNT, 237, 312, 207);
        label(L"Cursor position", 20, 351, 420, 24, true);
        position = combo(ID_POSITION, 20, 380, 207, {L"Current cursor", L"Fixed coordinates"});
        label(L"X", 235, 385, 16);
        x = edit(ID_X, 252, 380, 78, false);
        label(L"Y", 345, 385, 16);
        y = edit(ID_Y, 362, 380, 82, false);
        pick = btn(ID_PICK, L"Pick position", 20, 416, 207, 30);
        label(L"Start / stop (click to bind)", 20, 458, 207);
        key = control(L"BUTTON", L"", WS_TABSTOP | BS_OWNERDRAW | BS_NOTIFY,
                      ID_KEY, 20, 478, 207, 33);
        label(L"Emergency stop: F8", 237, 458, 207);
        start = btn(ID_START, L"Start", 237, 478, 99, 33);
        stop = btn(ID_STOP, L"Stop", 344, 478, 100, 33);
        apply(saved);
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
            detail = L"Ready. Use the hotkey, or Start (1 second to move).";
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
        setNum(h, t.hours);
        setNum(m, t.minutes);
        setNum(s, t.seconds);
        setNum(ms, t.milliseconds);
        setNum(offset, t.offset);
        select(button, t.button);
        select(type, t.doubleClick);
        select(repeat, t.repeat);
        setNum(count, t.count);
        select(position, t.fixed);
        setNum(x, t.x);
        setNum(y, t.y);
        SetWindowTextW(key, shortcutName(t.modifiers, t.key).c_str());
    }
    bool read(Settings& t, std::wstring& error, bool checkPosition) {
        t = saved;
        t.button = selected(button);
        t.doubleClick = selected(type);
        t.repeat = selected(repeat);
        t.fixed = selected(position);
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
    void enableControls() {
        const bool idle = !running && !picker;
        for (auto v : {h, m, s, ms, offset, button, type, repeat, position, key, pick})
            EnableWindow(v, idle);
        EnableWindow(count, idle && selected(repeat) == 1);
        EnableWindow(x, idle && selected(position) == 1);
        EnableWindow(y, idle && selected(position) == 1);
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
        HBRUSH oldBg = bg, oldSurface = surface;
        HFONT oldFont = font, oldTitle = titleFont;
        bg = CreateSolidBrush(colors.background);
        surface = CreateSolidBrush(colors.surface);
        font = CreateFontW(-px(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH, L"Segoe UI");
        titleFont = CreateFontW(-px(17), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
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
                SendMessageW(c.hwnd, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), px(21));
                SendMessageW(c.hwnd, CB_SETITEMHEIGHT, 0, px(21));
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
        if (running || picker || !cancel || !emergencyRegistered)
            return;
        Settings t;
        std::wstring error;
        if (!read(t, error, true)) {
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
        status = L"Running";
        detail =
            buttonStart ? L"Move the cursor now. F8 stops immediately." : L"F8 emergency stop.";
        enableControls();
        try {
            // Immutable settings snapshot; only UI thread owns both handles.
            auto args = std::make_unique<WorkerArgs>(
                WorkerArgs{t, cancel.value, hwnd, buttonStart ? 1000 : 0});
            WorkerArgs* raw = args.release();
            auto thread = _beginthreadex(nullptr, 0, workerEntry, raw, 0, nullptr);
            if (!thread) {
                delete raw;
                throw 1;
            }
            worker.value = reinterpret_cast<HANDLE>(thread);
        } catch (...) {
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
            select(position, 1);
            queueSave();
        }
        ShowWindow(hwnd, SW_SHOW);
        SetForegroundWindow(hwnd);
        detail = accepted ? L"Fixed position selected." : L"Position picker cancelled.";
        enableControls();
    }
    void paint() {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);
        RECT client{};
        GetClientRect(hwnd, &client);
        FillRect(dc, &client, bg ? bg : reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1));
        HPEN pen = CreatePen(PS_SOLID, 1, colors.border);
        auto oldPen = SelectObject(dc, pen);
        for (int yline : {70, 194, 344, 524}) {
            MoveToEx(dc, px(20), px(yline), nullptr);
            LineTo(dc, px(444), px(yline));
        }
        SelectObject(dc, oldPen);
        DeleteObject(pen);
        SetBkMode(dc, TRANSPARENT);
        auto oldFont = SelectObject(dc, font);
        SetTextColor(dc, running && !stopping       ? colors.status
                         : status == L"Unavailable" ? colors.danger
                                                    : colors.muted);
        RECT state{px(20), px(530), px(104), px(550)};
        DrawTextW(dc, status.c_str(), -1, &state, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        SetTextColor(dc, colors.muted);
        RECT info{px(107), px(528), px(444), px(576)};
        DrawTextW(dc, detail.c_str(), -1, &info, DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(dc, oldFont);
        EndPaint(hwnd, &ps);
    }
    void drawCombo(const DRAWITEMSTRUCT& d) {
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
        bool enabled = (d.itemState & ODS_DISABLED) == 0, primary = d.CtlID == ID_START && enabled;
        COLORREF fill = primary ? colors.accent : colors.surface,
                 textColor = primary   ? colors.accentText
                             : enabled ? colors.ink
                                       : colors.muted;
        if (d.itemState & ODS_SELECTED)
            fill = colors.border;
        HBRUSH brush = CreateSolidBrush(fill);
        FillRect(d.hDC, &d.rcItem, brush);
        DeleteObject(brush);
        HBRUSH border = CreateSolidBrush(primary ? colors.accent : colors.border);
        FrameRect(d.hDC, &d.rcItem, border);
        DeleteObject(border);
        auto old = SelectObject(d.hDC, font);
        SetBkMode(d.hDC, TRANSPARENT);
        SetTextColor(d.hDC, textColor);
        wchar_t name[64]{};
        GetWindowTextW(d.hwndItem, name, 64);
        RECT r = d.rcItem;
        DrawTextW(d.hDC, name, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        if (d.itemState & ODS_FOCUS) {
            InflateRect(&r, -px(3), -px(3));
            DrawFocusRect(d.hDC, &r);
        }
        SelectObject(d.hDC, old);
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
    switch (msg) {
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
            if (id == ID_START)
                app->begin(true);
            else if (id == ID_STOP)
                app->requestStop();
            else if (id == ID_PICK)
                app->pickPosition();
        }
        if (!app->running && !app->picker) {
            if (code == CBN_SELCHANGE) {
                if (id == ID_REPEAT || id == ID_POSITION)
                    app->enableControls();
                app->queueSave();
            }
            if (code == EN_CHANGE)
                app->queueSave();
        }
        return 0;
    }
    case WM_TIMER:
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
            if (d->CtlType == ODT_COMBOBOX) {
                d->itemHeight = app->px(21);
                return TRUE;
            }
        }
        break;
    case WM_DRAWITEM:
        if (lp) {
            auto& d = *reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            if (d.CtlType == ODT_COMBOBOX)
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
        SetTextColor(dc, IsWindowEnabled(child) ? app->colors.ink : app->colors.muted);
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
