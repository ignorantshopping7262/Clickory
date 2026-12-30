# Security policy and review

## Reporting vulnerabilities

Use the repository’s [private vulnerability reporting](https://github.com/ignorantshopping7262/Clickory/security/advisories/new) if enabled. If it is unavailable, open an issue requesting a private reporting channel without disclosing exploit details or personal information. Include the affected version, a minimal reproduction, and the impact when communicating privately.

## Supported versions

The current v1.4.0 release is the supported version. No response-time or security certification is promised.

## Threat model

Clickory is a portable mouse utility. It does not need an administrator account, passwords, network access, service installation, or access to personal files. It is not designed to defeat Windows security boundaries, anti-cheat systems, endpoint protection, or a hostile process running under the same Windows account.

## Code review

| Area | Finding |
|---|---|
| Network | Only the explicit Options command starts a temporary WinHTTP worker. Direct HTTPS GET requests use github.com and release-assets.githubusercontent.com. Automatic redirects, cookies and authentication are disabled. The checker accepts only this repository’s numeric release tags, limits the checksum to 128 bytes and the executable to under 2 MiB, and uses Windows CNG SHA-256. It never writes or runs downloads. GitHub sees normal connection metadata. The PE audit checks a fixed WinHTTP import list. No telemetry or account is used. |
| Privileges | The embedded manifest is `asInvoker` with `uiAccess=false`. No elevation, registry writes, scheduled tasks, service creation, startup entries or process launch. |
| File access | Configuration access is restricted to Clickory.ini and three numbered profile INIs beside the executable. Configuration is bounded to 4,096 bytes, parsed strictly with duplicate and unknown keys rejected, and read using a handle that rejects reparse points and multiply-linked files. Local-drive checks reject UNC and mapped network drives. Each directory component is checked for reparse points before opening the directory, and the resolved directory is checked again. This deliberately disables configuration in redirected or symlinked folders. The only writes are a uniquely named temporary configuration file and its atomic replacement, with failed temporary writes removed. A hostile process with write access to the same folder can still race file operations; keep Clickory in a folder you control. |
| Clipboard / input | There is no clipboard API, keyboard injection, key/mouse log, global input hook or screenshot capture. Native edit controls have copy/cut/paste/context-menu commands and clipboard shortcuts disabled. Current cursor mode sends paired mouse events; the picker reads the cursor once on an explicit click. |
| Hotkeys | Shortcut selection uses focused button key messages and modifier state only. Exactly one user-selected toggle hotkey plus the fixed F8 emergency stop are active. A replacement is registered before the previous one is removed, with rollback on conflict; the short registration transition may temporarily have both toggle registrations. Registrations are released on exit. Automation refuses to start without F8. |
| Threading | The UI owns all HWNDs, event and worker handles. Every session receives an immutable settings snapshot. The single click worker cannot overlap another session; a named session-local mutex also blocks parallel app instances. The worker waits on a cancellation event and a waitable timer together, checks cancellation again before injection, and posts one completion message. Stop signals the event without waiting on the UI. Completion and exit join the worker and close its handle before it can be reused. |
| Mouse safety | The worker rejects unavailable targets. Block clicks inside Clickory is optional and defaults to off, so automated clicks can activate the utility itself. When enabled the worker checks the visible window and process owning the hit window, and guards common Explorer taskbar and overflow windows in tray mode. A moving target may change between the check and delivery. Each SendInput batch contains balanced down/up pairs, and optional absolute virtual-desktop movement. If Windows accepts only part of a batch, a trailing unmatched down gets a best-effort release and automation stops. An already-submitted batch may complete after a stop request. A process cannot guarantee recovery if Windows rejects the release or the OS terminates it during injection. |
| Memory / resources | Fixed-size mouse event buffers, range-checked arithmetic, bounded configuration, RAII handles, owned worker args and GDI object cleanup. Session totals use an atomic 64-bit unsigned counter. The UI samples it only during sessions. No busy loop or per-click allocations in the normal path. |
| Binary hardening | PE32+ x64, NX/DEP, ASLR and high-entropy VA verified. GCC stack protection is enabled; the MSVC CI script additionally enables control-flow guard. MinGW compiler runtime support is linked statically; Windows' built-in system DLLs remain the only direct imports. The compiler's stack-protection runtime imports local cryptographic random-number functions; the optional release check uses Windows HTTPS certificate validation. |
| Supply chain | The cross compiler was obtained from Debian's signed package index and checksum-validated packages. No arbitrary downloaded executable or third-party auto-clicker is used. CI pins official checkout, artifact upload and download actions to immutable commit hashes, and the Debian release-build container and cross-compiler packages to specific versions. Build and test jobs use contents: read; the separate, main-branch-only release job has contents: write and verifies the approved checksum before publishing. |

## Limitations

This source review and direct-import audit are not a formal third-party security certification, antivirus verdict or proof of the behavior of every OS system library. In particular, actual SendInput delivery, picker click capture, DPI rendering, physical hotkey delivery, timing accuracy and resource use under Windows require the explicit interactive testing checklist.

A matching digest from the same GitHub release does not authenticate the publisher. The executable is not Authenticode-signed. Verify its SHA-256 or reproduce the build from the full source.
