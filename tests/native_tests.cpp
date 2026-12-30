// Tests the actual Win32 timer, handle lifecycle, event construction and settings I/O.
// Does NOT send input into a runner's desktop. The interactive checklist is separate.
#define wWinMain clickoryAppEntry
#include "../src/main.cpp"
#undef wWinMain
#include <atomic>
#include <iostream>

#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            std::cerr << "FAIL line " << __LINE__ << ": " #x "\n";                                 \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)
std::atomic<int> clickCount{0};
Result mockClick(const Settings&) {
    ++clickCount;
    return Result::Completed;
}
struct TestWorker {
    Settings settings;
    HANDLE stop;
    Result result = Result::InvalidSettings;
};
unsigned __stdcall testWorker(void* p) {
    auto* a = static_cast<TestWorker*>(p);
    a->result = runClicks(a->settings, a->stop, 0, mockClick);
    return 0;
}
int main() {
    CHECK(!ordinaryDirectoryPath(L"relative"));
    CHECK(!ordinaryDirectoryPath(L"\\\\example.invalid\\share"));
    Settings s;
    constexpr DWORD down[] = {MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_RIGHTDOWN, MOUSEEVENTF_MIDDLEDOWN};
    constexpr DWORD up[] = {MOUSEEVENTF_LEFTUP, MOUSEEVENTF_RIGHTUP, MOUSEEVENTF_MIDDLEUP};
    for (int button = 0; button < 3; ++button)
        for (int dbl = 0; dbl < 2; ++dbl) {
            s.button = button;
            s.doubleClick = dbl;
            InputBatch b;
            CHECK(makeBatch(s, b) == Result::Completed);
            CHECK(b.n == (dbl ? 4u : 2u));
            for (unsigned i = 0; i < b.n; ++i) {
                CHECK(b.events[i].type == INPUT_MOUSE);
                CHECK(b.events[i].mi.dwFlags == (i % 2 ? up[button] : down[button]));
            }
            CHECK(b.up == up[button]);
        }
    s.button = 5;
    InputBatch invalid;
    CHECK(makeBatch(s, invalid) == Result::InvalidSettings);
    s.button = 0;
    POINT cursor{};
    if (GetCursorPos(&cursor) && monitorPoint(cursor.x, cursor.y)) {
        s.fixed = 1;
        s.x = cursor.x;
        s.y = cursor.y;
        s.doubleClick = 1;
        InputBatch b;
        CHECK(makeBatch(s, b) == Result::Completed);
        CHECK(b.n == 5);
        CHECK(b.events[0].mi.dwFlags ==
              (MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK));
        CHECK(b.events[0].mi.dx >= 0 && b.events[0].mi.dx <= 65535);
        CHECK(b.events[0].mi.dy >= 0 && b.events[0].mi.dy <= 65535);
        s.x = INT32_MAX;
        s.y = INT32_MAX;
        InputBatch unavailable;
        CHECK(makeBatch(s, unavailable) == Result::PositionUnavailable);
    } else
        std::cout << "SKIP live-monitor geometry: desktop unavailable.\n";
    s = Settings{};
    s.milliseconds = 3;
    s.count = 6;
    s.repeat = 1;
    s.offset = 1;
    Handle stop(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    CHECK(stop);
    clickCount = 0;
    CHECK(runClicks(s, stop.value, 0, mockClick) == Result::Completed);
    CHECK(clickCount == 6);
    std::atomic_uint64_t total{0};
    s.doubleClick = 1;
    CHECK(runClicks(s, stop.value, 5, mockClick, &total) == Result::Completed);
    CHECK(total == 12);
    s.doubleClick = 0;
    updates::Version version{};
    CHECK(updates::parseVersion(L"v1.10.0", version) && version > updates::current);
    for (auto invalidTag : {L"v1.0", L"v1.1.1/other", L"v01.0.0", L"v1.a.0", L"v1.1.222222"})
        CHECK(!updates::parseVersion(invalidTag, version));
    std::string digest =
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad  Clickory.exe\n";
    CHECK(updates::verify("abc", digest));
    CHECK(!updates::verify("abd", digest));
    CHECK(!updates::verify("abc", digest + digest));
    CHECK(SetEvent(stop.value));
    clickCount = 0;
    CHECK(runClicks(s, stop.value, 0, mockClick) == Result::Stopped);
    CHECK(clickCount == 0);
    CHECK(ResetEvent(stop.value));
    s.hours = 999;
    s.milliseconds = 0;
    s.offset = 0;
    s.repeat = 0;
    TestWorker longWait{s, stop.value};
    Handle thread(
        reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, testWorker, &longWait, 0, nullptr)));
    CHECK(thread);
    Sleep(20);
    CHECK(SetEvent(stop.value));
    CHECK(WaitForSingleObject(thread.value, 2000) == WAIT_OBJECT_0);
    CHECK(longWait.result == Result::Stopped && clickCount == 0);
    CHECK(ResetEvent(stop.value));
    s.hours = 0;
    s.milliseconds = 1;
    TestWorker unlimited{s, stop.value};
    Handle thread2(
        reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, testWorker, &unlimited, 0, nullptr)));
    CHECK(thread2);
    for (int i = 0; i < 200 && clickCount < 3; ++i)
        Sleep(10);
    CHECK(SetEvent(stop.value));
    CHECK(WaitForSingleObject(thread2.value, 2000) == WAIT_OBJECT_0);
    CHECK(unlimited.result == Result::Stopped && clickCount >= 3);
    int completed = clickCount;
    Sleep(20);
    CHECK(clickCount == completed);
    CHECK(ResetEvent(stop.value));
    s.repeat = 1;
    s.count = 1;
    DWORD before = 0, after = 0;
    CHECK(GetProcessHandleCount(GetCurrentProcess(), &before));
    for (int i = 0; i < 30; ++i)
        CHECK(runClicks(s, stop.value, 0, mockClick) == Result::Completed);
    CHECK(GetProcessHandleCount(GetCurrentProcess(), &after));
    CHECK(after <= before + 2);
    wchar_t tmp[MAX_PATH + 1]{};
    DWORD len = GetTempPathW(MAX_PATH, tmp);
    CHECK(len > 0 && len < MAX_PATH);
    std::wstring dir = std::wstring(tmp) + L"Clickory-test-" +
                       std::to_wstring(GetCurrentProcessId()) + L"-" +
                       std::to_wstring(GetTickCount64());
    CHECK(CreateDirectoryW(dir.c_str(), nullptr));
    std::wstring ini = dir + L"\\Clickory.ini";
    Settings out;
    CHECK(loadSettings(ini, out) == LoadResult::Missing);
    s.x = -1280;
    s.y = 25;
    s.dark = 1;
    CHECK(saveSettings(ini, s));
    CHECK(loadSettings(ini, out) == LoadResult::Ok);
    CHECK(clickory::serialize(s) == clickory::serialize(out));
    s.count = 3;
    CHECK(saveSettings(ini, s));
    CHECK(loadSettings(ini, out) == LoadResult::Ok);
    CHECK(out.count == 3);
    CHECK(DeleteFileW(ini.c_str()));
    CHECK(RemoveDirectoryW(dir.c_str()));
    std::cout << "Native event pairing, Win32 timing and cancellation, handle lifecycle and "
                 "configuration I/O passed.\n";
}
