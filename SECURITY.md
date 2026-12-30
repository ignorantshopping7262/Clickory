# Security policy and review

## Reporting vulnerabilities

Use the repository’s [private vulnerability reporting](https://github.com/ignorantshopping7262/Clickory/security/advisories/new) if enabled. If it is unavailable, open an issue requesting a private reporting channel without disclosing exploit details or personal information. Include the affected version, a minimal reproduction, and the impact when communicating privately.

## Supported versions

The current v1.2.0 release is the supported version. No response-time or security certification is promised.

## Threat model

Clickory is a local, foreground mouse utility. It does not need an administrator account, passwords, network access, service installation, or access to personal files. It is not designed to defeat Windows security boundaries, anti-cheat systems, endpoint protection, or a hostile process running under the same Windows account.

## Code review

| Area | Finding |
|---|---|
| Network | No network code, socket, HTTP client, URLs, telemetry, account or update logic in the application. Release PE inspection identified only Windows system DLL imports and no network API imports. |
| Privileges | The embedded manifest is `asInvoker` with `uiAccess=false`. No elevation, registry writes, scheduled tasks, service creation, startup entries or process launch. |
| File access | Only the executable directory and an explicit `Clickory.ini` are inspected. Configuration is bounded to 4,096 bytes, parsed strictly with duplicate and unknown keys rejected, and read using a handle that rejects reparse points and multiply-linked files. Local-drive checks reject UNC and mapped network drives. Each directory component is checked for reparse points before opening the directory, and the resolved directory is checked again. This deliberately disables configuration in redirected or symlinked folders. The only writes are a uniquely named temporary configuration file and its atomic replacement, with failed temporary writes removed. A hostile process with write access to the same folder can still race file operations; keep Clickory in a folder you control. |
| Clipboard / input | There is no clipboard API, keyboard injection, key/mouse log, global input hook or screenshot capture. Native edit controls have copy/cut/paste/context-menu commands and clipboard shortcuts disabled. Current cursor mode sends paired mouse events; the picker reads the cursor once on an explicit click. |
| Hotkeys | Shortcut selection uses focused button key messages and modifier state only. Exactly one user-selected toggle hotkey plus the fixed F8 emergency stop are active. A replacement is registered before the previous one is removed, with rollback on conflict; the short registration transition may temporarily have both toggle registrations. Registrations are released on exit. Automation refuses to start without F8. |
| Threading | The UI owns all HWNDs, event and worker handles. Every session receives an immutable settings snapshot. The single process-local worker cannot overlap another session; a named session-local mutex also blocks parallel app instances. The worker waits on a cancellation event and a waitable timer together, checks cancellation again before injection, and posts one completion message. Stop signals the event without waiting on the UI. Completion and exit join the worker and close its handle before it can be reused. |
| Mouse safety | Each SendInput batch contains balanced down/up pairs, and optional absolute virtual-desktop movement. If Windows accepts only part of a batch, a trailing unmatched down gets a best-effort release and automation stops. An already-submitted batch may complete after a stop request. A process cannot guarantee recovery if Windows rejects the release or the OS terminates it during injection. |
| Memory / resources | Fixed-size mouse event buffers, range-checked arithmetic, bounded configuration, RAII handles, owned worker args and GDI object cleanup. Unlimited clicking does not increment a potentially overflowing counter. No busy loop or per-click allocations in the normal path. |
| Binary hardening | PE32+ x64, NX/DEP, ASLR and high-entropy VA verified. GCC stack protection is enabled; the MSVC CI script additionally enables control-flow guard. MinGW compiler runtime support is linked statically; Windows' built-in system DLLs remain the only direct imports. The compiler's stack-protection runtime imports local cryptographic random-number functions; the application does not open accounts, collect credentials, use certificates, or connect to a network. |
| Supply chain | The cross compiler was obtained from Debian's signed package index and checksum-validated packages. No arbitrary downloaded executable or third-party auto-clicker is used. CI pins official checkout, artifact upload and download actions to immutable commit hashes, and the Debian release-build container and cross-compiler packages to specific versions. Build and test jobs use contents: read; the separate, main-branch-only release job has contents: write and verifies the approved checksum before publishing. |

## Limitations

This source review and direct-import audit are not a formal third-party security certification, antivirus verdict or proof of the behavior of every OS system library. In particular, actual SendInput delivery, picker click capture, DPI rendering, physical hotkey delivery, timing accuracy and resource use under Windows require the explicit interactive testing checklist.

The executable is not Authenticode-signed. Verify its SHA-256 or reproduce the build from the full source.
