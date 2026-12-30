// Interactive Windows integration test. Run from an isolated build folder.
// The click worker cannot inject input into the desktop in this test binary.
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <iostream>
static UINT mockSend(UINT n, INPUT*, int) {
    return n;
}
#define SendInput mockSend
#define wWinMain clickoryAppEntry
#include "../src/main.cpp"
#undef wWinMain
#undef SendInput

#define CHECK(e)                                                                                   \
    do {                                                                                           \
        if (!(e)) {                                                                                \
            std::cerr << "FAIL line " << __LINE__ << ": " #e "\n";                                 \
            return 1;                                                                              \
        }                                                                                          \
    } while (false)
void pump(int ms) {
    auto end = GetTickCount64() + ms;
    do {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Sleep(5);
    } while (GetTickCount64() < end);
}
int main() {
    auto instance = GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.hInstance = instance;
    wc.lpfnWndProc = MainProc;
    wc.lpszClassName = kClass;
    CHECK(RegisterClassW(&wc));
    App a(instance);
    a.path = configPath();
    CHECK(!a.path.empty());
    Settings tmp;
    CHECK(loadSettings(a.path, tmp) == LoadResult::Missing);
    for (int i = 1; i <= 3; i++)
        CHECK(loadSettings(a.slotPath(i), tmp) == LoadResult::Missing);
    auto w = CreateWindowW(kClass, L"Clickory test", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, 20, 20,
                           CLIENT_W, CLIENT_H, nullptr, nullptr, instance, &a);
    CHECK(w && a.emergencyRegistered && a.activeRegistered);
    ShowWindow(w, SW_SHOW);
    pump(100);
    auto press = [&](int id) { SendMessageW(GetDlgItem(w, id), BM_CLICK, 0, 0); };
    CHECK(!a.saved.protect && !IsWindowVisible(a.h) && !IsWindowVisible(a.count));
    press(ID_TIMING);
    CHECK(IsWindowVisible(a.ms) && IsWindowVisible(a.offset) &&
          !IsWindowVisible(GetDlgItem(w, ID_PRESET)));
    press(ID_TIMING);
    CHECK(!IsWindowVisible(a.ms));
    for (int i = 0; i < 5; ++i) {
        press(ID_PRESET + i);
        CHECK(a.read(tmp, a.detail, false) && clickory::interval(tmp) == 1000 / speeds[i]);
        CHECK(a.chosen(ID_PRESET + i));
        if (i < 3)
            a.profile(i + 1, true);
    }
    for (int i = 1; i <= 3; i++) {
        a.profile(i, false);
        CHECK(a.chosen(ID_PRESET + i - 1));
    }
    a.option(10);
    a.profile(1, false);
    CHECK(a.saved.protect);
    a.option(10);
    CHECK(!a.saved.protect);
    press(ID_MOUSE + 2);
    press(ID_KIND + 1);
    press(ID_MODE + 1);
    press(ID_TARGET + 1);
    CHECK(a.mouse == 2 && a.kind == 1 && a.mode && a.target && IsWindowEnabled(a.count) &&
          IsWindowEnabled(a.x));
    a.option(7);
    CHECK(GetWindowLongW(w, GWL_EXSTYLE) & WS_EX_TOPMOST);
    a.option(7);
    CHECK(!(GetWindowLongW(w, GWL_EXSTYLE) & WS_EX_TOPMOST));
    a.option(8);
    ShowWindow(w, SW_MINIMIZE);
    pump(150);
    CHECK(a.inTray && !IsWindowVisible(w));
    SendMessageW(w, WM_TRAY, 1, WM_LBUTTONUP);
    CHECK(!a.inTray && IsWindowVisible(w));
    press(ID_KEY);
    CHECK(a.binding);
    SendMessageW(w, WM_HOTKEY, EMERGENCY_ID, 0);
    CHECK(!a.binding);
    press(ID_KEY);
    a.capture(VK_F23);
    CHECK(!a.binding && a.registeredKey == VK_F23);
    a.select(a.delay, 4);
    press(ID_START);
    CHECK(a.running && a.status == L"Starting");
    SendMessageW(w, WM_HOTKEY, EMERGENCY_ID, 0);
    pump(100);
    CHECK(!a.running && !a.total.load());
    a.select(a.delay, 1);
    RECT r{};
    GetWindowRect(w, &r);
    a.setNum(a.x, r.left + 40);
    a.setNum(a.y, r.top + 40);
    press(ID_PRESET + 4);
    a.setNum(a.count, 1);
    press(ID_START);
    pump(160);
    CHECK(!a.running && a.total == 2);
    a.option(10);
    press(ID_START);
    pump(160);
    CHECK(!a.running && !a.total.load() && a.detail.find(L"Unsafe") != std::wstring::npos);
    POINT cursor{};
    CHECK(GetCursorPos(&cursor));
    SetWindowPos(w, HWND_TOPMOST, cursor.x - 30, cursor.y - 30, 0, 0, SWP_NOSIZE);
    press(ID_TARGET);
    CHECK(a.read(tmp, a.detail, false) && unsafeTarget(tmp, w));
    tmp.protect = 0;
    CHECK(!unsafeTarget(tmp, w));
    SetWindowPos(w, HWND_NOTOPMOST, 20, 20, 0, 0, SWP_NOSIZE);
    press(ID_TARGET + 1);
    a.setNum(a.x, 5);
    a.setNum(a.y, 5);
    a.setNum(a.count, 75);
    press(ID_START);
    pump(1200);
    CHECK(a.running && a.cps > 0 && a.total > 0);
    pump(1500);
    CHECK(!a.running && a.total == 150 && a.cps == 0);
    press(ID_MODE);
    SendMessageW(w, WM_HOTKEY, a.activeId, 0);
    pump(120);
    CHECK(a.running);
    SendMessageW(w, WM_HOTKEY, EMERGENCY_ID, 0);
    pump(150);
    CHECK(!a.running && a.total > 0);
    SendMessageW(w, WM_CLOSE, 0, 0);
    CHECK(loadSettings(a.path, tmp) == LoadResult::Ok && tmp.tray && tmp.key == VK_F23 &&
          tmp.delay == 0 && tmp.protect);
    CHECK(DeleteFileW(a.path.c_str()));
    for (int i = 1; i <= 3; i++)
        CHECK(DeleteFileW(a.slotPath(i).c_str()));
    std::cout << "Controls, profiles, tray, pinning, emergency stop, self-target protection and "
                 "live session counters passed.\n";
}
