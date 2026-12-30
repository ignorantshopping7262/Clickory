<div align="center">
  <img src="assets/Clickory.png" width="72" alt="Clickory icon">

  # Clickory

  A small, open-source autoclicker for Windows. No installer, accounts, telemetry, or additional runtime downloads.

  [Download for Windows x64](https://github.com/ignorantshopping7262/Clickory/releases/latest/download/Clickory.exe) · [Releases](https://github.com/ignorantshopping7262/Clickory/releases) · [Source and security review](SECURITY.md)

</div>

## Getting started

1. Download **Clickory.exe** from the latest [release](https://github.com/ignorantshopping7262/Clickory/releases/latest).
2. Place the executable in a writable folder on a local disk, such as a folder in Downloads.
3. Double-click it. No installation or administrator privileges are required.
4. Choose a speed or open **Custom interval** to enter hours, minutes, seconds, milliseconds and jitter. Select a mouse button and click type. Choose **Set count** for a limited session, or leave **Until stopped** selected.
5. Choose **Follow cursor** or **Fixed point**. For a fixed point, click **Pick** or enter X and Y coordinates.
6. Press **F6** (default) to start or stop. Press **F8** to stop in an emergency.

The executable is unsigned. Windows may show a SmartScreen warning. Verify its checksum and review the source before deciding to run it; a matching hash does not establish a publisher's identity.

<p align="center">
  <img src="assets/interface.png" width="430" alt="Clickory with the default 100 ms interval and F6 shortcut">
</p>

## Features

| Setting | Options |
| --- | --- |
| Click interval | Hours, minutes, seconds and milliseconds; minimum 1 ms |
| Speed presets | 1, 5, 10, 20 or 50 operations per second |
| Jitter | Optional ± offset in milliseconds |
| Mouse action | Left, right or middle; single or double click |
| Repeat | Until stopped or a specified number of operations |
| Position | Current cursor or fixed screen coordinates, with a position picker |
| Shortcuts | Configurable global start/stop key and dedicated emergency stop |
| Countdown | Auto, Off, 1, 3 or 5 seconds |
| Profiles | Three local slots with separate Save and Load commands |
| Window | Dark mode, per-monitor DPI, optional always-on-top and minimize to tray |
| Session | Measured clicks per second and total clicks in the current or last session |

**Live CPS** measures complete clicks submitted to Windows over roughly the last second. **Clicks** resets when you start and stays visible after you stop. Neither value measures what the target application actually processed.

Presets change the interval. Double-click mode counts two consecutive clicks as one operation, so the 10 preset with Double can send about 20 clicks per second. Repeat counts operations. Jitter resets to zero if a new preset would make the current offset invalid. A random offset of 10 ms with a 100 ms interval selects a new interval between 90 and 110 ms for each operation. Set the offset to zero to disable variation.

### Keyboard shortcuts

| Key | Action |
| --- | --- |
| F6 (default) | Start or stop clicking |
| F8 (fixed) | Emergency stop |
| Esc / right click | Cancel the position picker |

Click the shortcut button while stopped, then press one keyboard key, optionally with Ctrl, Alt, Shift or Win. Click again or move focus away to cancel. F8 alone is reserved for emergency stop and F12 for the debugger. Windows may intercept system shortcuts or reject a binding. A failed change keeps the previous shortcut.

Choose a key you rarely type. The shortcut is global, so a plain letter can start clicking while you type in another app. With **Auto**, the Start button gives you a second to move the pointer and the shortcut skips that delay. Other countdown choices apply to both. The first click follows the chosen interval. F8 cancels the countdown too.

### Profiles and window options

Choose **Profiles → Save to profile** to replace a slot with your current click settings, countdown and hotkey. Choose **Load profile** to restore it. A shortcut conflict leaves the current configuration intact. Always-on-top and tray preferences apply across profiles.

Enable **Options → Minimize to tray** and minimize the window. Click the tray icon to restore it. Minimizing keeps the session and shortcuts active. Closing the window stops the worker and exits. **Always on top** keeps the window visible over ordinary windows.

**Options → Block clicks inside Clickory** is off by default, including after upgrading from 1.3.0. With it off, automated clicks can activate Clickory controls. Press F8 to stop. Turn it on to stop a session before a click targets the Clickory window. The choice is saved across restarts and applies to all profiles. Moving the window or pointer during input can still race this check.

Settings are stored in the plain-text `Clickory.ini` beside the executable. Profiles use Clickory.profile1.ini through Clickory.profile3.ini in the same folder. Close Clickory and remove the main file to reset preferences. Existing 1.x settings load automatically. Clicking never resumes automatically on launch.

## System requirements

- Windows 10 or Windows 11, x64.
- A standard user account and a writable local folder for settings.
- No installer, Microsoft Visual C++ Redistributable download, .NET runtime, administrator access, or internet connection is required to run the application.

## Security and privacy

Clickory works offline. There are no accounts, telemetry, clipboard collection, global input hooks, keyboard injection, registry writes, process launches or automatic startup. Clickory uses Windows SendInput for mouse actions and writes only local configuration files.

### Optional release check

**Options → Check GitHub for updates** makes a one-time HTTPS request to GitHub. Clickory downloads the latest public Clickory.exe and SHA256SUMS.txt into memory, verifies SHA-256, reports the version and discards both. Nothing is installed or executed. GitHub and its asset host receive ordinary connection data such as your IP address. No settings, hotkeys or session statistics are sent. There are no periodic checks. Direct HTTPS is required, so proxy-only networks can prevent a check.

A match verifies consistency with the checksum in that release. A compromised publisher could replace both files. Verify your own downloaded copy separately.

The build is statically linked to its compiler runtime; the released executable imports Windows system DLLs. It includes a non-elevating manifest and standard executable hardening. The [security review](SECURITY.md) explains the implementation, scope, and limits of these findings; the [verification report](VERIFICATION.md) distinguishes passed checks from tests that still require an interactive Windows desktop.

## Verify the download

Download [SHA256SUMS.txt](https://github.com/ignorantshopping7262/Clickory/releases/latest/download/SHA256SUMS.txt) from the same release as the executable. Open PowerShell in their folder:

```powershell
Get-FileHash .\Clickory.exe -Algorithm SHA256
Get-Content .\SHA256SUMS.txt
```

The two SHA-256 values must match (case-insensitive). If they differ, do not run the file. For a stronger source-to-binary check, reproduce the build using the exact Linux toolchain below and compare the resulting checksum.

## Build from source

Build tools are needed only when building, not when running Clickory.

### Windows (Microsoft Visual C++)

Install the official Visual Studio 2022 Build Tools with **Desktop development with C++** and a Windows SDK. Open an **x64 Native Tools Command Prompt for VS 2022** at the repository root:

```bat
powershell -NoProfile -File scripts\build-windows.ps1
powershell -NoProfile -File scripts\test-windows.ps1
```

### Linux (reproducible release build)

On Debian 13, install the signed Debian cross-toolchain packages:

```bash
sudo apt install g++-mingw-w64-x86-64-win32 binutils-mingw-w64-x86-64 g++ python3
./scripts/build-linux.sh
./scripts/test-linux.sh
python3 scripts/audit-pe.py build/Clickory.exe
```

The v1.4.0 release uses GCC 14.2.0 (Debian `14.2.0-19+27+b1`), MinGW-w64 `12.0.0-5` and GNU binutils `2.44-3+12+b1`. The [CI workflow](.github/workflows/windows.yml) pins these packages and checks the release executable against its registered checksum before publishing. Both build methods produce `build/Clickory.exe` and `build/SHA256SUMS.txt`. Different compiler versions or MSVC builds will produce different hashes.

## Known limitations

- Windows scheduling can make actual intervals longer than the configured value, especially at very short intervals. Clickory does not busy-spin or catch up with bursts.
- Windows may prevent mouse injection into elevated applications or protected desktops. Clickory does not bypass those protections.
- An in-flight mouse event batch may finish after a stop request.
- Settings persistence is disabled when the executable's directory is unavailable, remote, or contains reparse points (for example, redirected or symlinked directories).
- Interactive desktop behavior and mixed-DPI rendering still require the [manual acceptance checklist](VERIFICATION.md).
- Automated clicking must comply with the target application's rules.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md) for development and testing guidelines. Report ordinary bugs through [GitHub Issues](https://github.com/ignorantshopping7262/Clickory/issues); follow [SECURITY.md](SECURITY.md) for security reports.

Clickory's application source is licensed under the [MIT License](LICENSE). Compiler runtime notices are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
