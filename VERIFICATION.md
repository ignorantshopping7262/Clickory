# Clickory v1.4.0 verification

Local Windows settings, engine, native and interactive UI tests passed. The UI test substitutes a mock for SendInput. It checked clicks inside Clickory with the default off and with blocking enabled, cursor and fixed targets, F8 cancellation, profile independence, saved preferences and conditional controls. Settings tests covered pre-1.3 and 1.3 files, plus invalid protection values. Verified the default and expanded layouts at 125% scaling and the checked menu item after restarting. Physical input delivery and other display scales remain manual checks.

[Candidate CI](https://github.com/ignorantshopping7262/Clickory/actions/runs/52780268055) · [Registered checksum](release/v1.4.0/SHA256SUMS.txt)

## Historical Clickory v1.3.0 verification

[Candidate CI](https://github.com/ignorantshopping7262/Clickory/actions/runs/52759721639) passed both build jobs. The 330,240-byte x64 release candidate passed the PE import and hardening audit. See the [registered SHA-256](release/v1.3.0/SHA256SUMS.txt).

## Local Windows x64 checks

- Built with GCC 16.2.0. Settings, engine and native tests passed, including legacy INI migration, click counts, timer cancellation, version parsing, checksum mismatch and malformed checksum rejection.
- The interactive integration test in tests/ui_tests.cpp replaces SendInput with a test function. It passed presets, segmented choices, three profile round trips, pinning, tray restore, shortcut capture, countdown cancellation, F8 dispatch, both self-target guards, live CPS and session totals. To repeat, compile it as a console test with the same libraries as native_tests.cpp. Use an isolated empty executable folder on an interactive Windows desktop with Clickory closed and F6, F8 and F23 available.
- Verified the manual Options command against the live public v1.2.0 assets before publication. Checked the release candidate at 125% scaling, including the countdown, picker cancellation and selection, and hotkey persistence via window messages.
- A local timer stress run completed 50,000 simulated double operations at a requested 1 ms interval in 72.438 s. Process handles were 128 before and after. No actual mouse input was sent. This is a short stress sample, not a sustained timing guarantee.
- The hidden idle release candidate used 11,440,128 bytes of working set and 2,113,536 private bytes. Windows reported zero additional process CPU time over six seconds. Visible-window use and longer sessions may differ.

Physical shortcut delivery, real mouse delivery to external applications, mixed-DPI displays, long-duration testing and network tracing remain manual checks.

## Historical Clickory v1.2.0 verification

Windows x64 local settings, engine and native tests passed with GCC 16.2.0. Checked the default window and the enabled repeat count and fixed coordinates at 125% scaling. A separate window-message test checked shortcut changes, reserved-key rejection and settings persistence. These checks did not inject mouse input.

[Candidate CI](https://github.com/ignorantshopping7262/Clickory/actions/runs/52753262000) · [Registered checksum](release/v1.2.0/SHA256SUMS.txt)

## Historical Clickory v1.1.0 verification

Local Windows x64 checks passed with GCC 16.2.0 for settings, engine and native tests. An isolated window-message test on the local build and CI candidate loaded Shift+F6 with a legacy light preference, rejected F12, bound F23 and verified the saved shortcut and dark preference. No mouse input was injected.

[Candidate CI](https://github.com/ignorantshopping7262/Clickory/actions/runs/52751539144) passed both build jobs. The 289280-byte MinGW executable passed the PE audit. See the [registered checksum](release/v1.1.0/SHA256SUMS.txt).

## Historical Clickory v1.0.0 — verification

## Verified in the development environment

- Cross-compiler: official Debian signed archive, GCC 14.2.0 Win32 x64, MinGW-w64 12.0.0, GNU binutils 2.44.
- Native Windows x64 release compiled with C++17 and GCC warnings treated as errors.
- Portable settings and engine tests executed successfully on Linux with AddressSanitizer and UndefinedBehaviorSanitizer. LeakSanitizer could not operate with this executor's ptrace restrictions and was disabled; its result is not claimed.
- Settings tests passed: unit conversions, bounds/overflows, jitter limits, buttons/click type, repeat count, hotkey combinations, strict configuration parsing/round trip, negative and virtual-desktop coordinate normalization.
- Engine tests passed: finite count, indefinite operation terminating on cancellation, grace, bounded jitter, cancellation before injection, propagated input/timer/coordinate errors, invalid configuration and partial-input release decisions.
- The Win32-specific native test binary compiled with warnings treated as errors. It covers construction of the single/double click event batches for all three buttons, fixed virtual-screen movement, cancellable timers, exact finite count, unlimited cancellation, handle lifetime and real configuration file I/O. It was **not executed** here.
- Final public-release review found and hardened intermediate configuration-directory reparse-point handling, removed the obsolete private-repository publication script, and consistently formatted the source.
- Static release audit passed: PE32+ Windows GUI x64, ASLR, high entropy, NX/DEP, asInvoker, PerMonitorV2, below 2 MB, and direct system DLL imports only. No directly imported network, registry-setting, clipboard, keyboard-injection, global-hook, or process-launch functions.
- Two independent builds of the final public-release candidate produced byte-identical executables. The release pipeline also checks the rebuilt binary against the registered SHA-256.
- The current official checkout, upload-artifact and download-artifact release tags were resolved to commits. The Debian 13 release container is pinned to its official amd64 image digest.
- Final release candidate executable: 284160 bytes.
- SHA-256: `9c95352769ca5c4665beff2ecc0260d787853e6e7bb550ce299616a02cc9e8b7`

## Not executed

The environment was Linux rather than Windows. An attempt to launch Wine with an isolated Xvfb desktop failed because the execution environment denied local Unix-domain sockets; no Windows-compatible GUI or timer tests ran. The [Actions runs](https://github.com/ignorantshopping7262/Clickory/actions) show the actual results of native Windows and Linux CI. The release job requires both build/test jobs to pass and the rebuilt Linux executable to match the registered checksum.

## Interactive Windows 10 / Windows 11 acceptance checklist

Use an isolated, harmless test window (e.g. a blank Notepad document or a local test webpage). Never test clicks against a sensitive or destructive control. Run on both Windows 10 and Windows 11, x64, as a standard user.

- [ ] Double-click the portable executable: no console, no installer, no elevation prompt; verify app icon.
- [ ] Verify all fields, keyboard tab navigation, permanent dark mode, accessible labels, and normal rendering at 100%, 125%, 150% and 200% DPI.
- [ ] Move between monitors with mixed DPI; position picker selects visible points on each, including negative X/Y. Cancel with Escape and right click.
- [ ] Verify current cursor and fixed X/Y clicking with left, middle and right buttons; a double operation delivers two complete presses.
- [ ] Test specified count (1, 10, 100) and continuous mode; confirm no overlap after rapid repeat start/stop.
- [ ] Verify interval (1 ms, 100 ms, 1 s) and jitter range using an isolated click-event counter. Measure actual interval distribution under idle and loaded CPU; Windows scheduling and target behavior can add delay.
- [ ] Verify configurable toggle hotkey and F8 from another window, conflicts with another registered hotkey, cancellation during a long wait, closing during a fast session, and no stuck mouse button.
- [ ] Verify safe stop if a fixed monitor is disconnected, and that elevated/secure desktops are not bypassed.
- [ ] Verify settings persist on valid edits and exit; malformed settings fall back to defaults; an unwritable directory reports save failure.
- [ ] Observe idle and high-rate CPU, RAM and process handle/GDI counts in Task Manager or Process Explorer. Confirm no persistent worker, processes, services, tasks or registry modifications.
- [ ] With an OS network monitor, verify offline operation before any explicit check, then confirm only expected GitHub requests during the manual check. The static audit alone is not a dynamic network monitor.
- [ ] Verify the official MSVC build and Windows CI test results in GitHub Actions.

No interactive item above is represented as having passed.
