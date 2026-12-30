# Changelog

## 1.4.0

- Automated clicks inside Clickory are allowed by default. Enable **Options → Block clicks inside Clickory** to stop a session on a self-click. The setting applies to all profiles. F8 remains the emergency stop.
- A dark slate status bar groups session state, live CPS and total clicks.
- Choose a speed directly or open **Custom interval** for precise timing and jitter. Count and coordinate fields appear when you select **Set count** or **Fixed point**.

## 1.3.0

- A smaller charcoal window replaces dropdowns with direct controls for mouse button, click type, repeat mode and target. The status shows countdown, running and stopped states.
- Choose 1, 5, 10, 20 or 50 operations per second. Live CPS counts individual clicks, including both clicks of a double operation.
- Choose Auto, Off, 1, 3 or 5 seconds for the countdown. F8 stops an active session or cancels the countdown.
- Save and load three local profiles. Options include always-on-top and minimize to tray.
- The worker checks for self-clicks before sending input, compensates for processing time and rechecks cancellation before delivery.
- The optional GitHub check verifies the release executable against its SHA-256 in memory. Clickory stays offline unless you select the check.

## 1.2.0

- The same compact window now uses a near-black background, rounded fields and blue focus borders.
- The header shows whether Clickory is stopped, running or stopping. The Start and Stop buttons change color to show which action is available.
- Your click settings and hotkey carry over. F8 remains the emergency stop.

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
