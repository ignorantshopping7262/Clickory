# Changelog

## 1.1.0

- Click the start/stop shortcut button and press a key with optional modifiers. Existing shortcuts and click settings carry over.
- Dark mode is always on. Older light-mode settings are accepted and ignored.
- Fixed SHA-256 generation in the Windows build. CI independently verifies the checksum.

## 1.0.0

- Introduces a portable, native Windows x64 autoclicker with configurable intervals, optional random variation, three mouse buttons, single/double clicking and repeat modes.
- Supports current-cursor and fixed-position clicking, a screen position picker, customizable start/stop hotkey and F8 emergency stop.
- Includes light and dark themes, per-monitor DPI awareness, local plain-text settings and a custom icon.
- Adds validated input, cancellable timing, balanced mouse-event batches and protection against overlapping sessions.
- Includes source, build scripts, portable and native Windows tests, executable checksum, and a documented security review.

The executable is unsigned. Interactive Windows acceptance testing is not represented as complete.
