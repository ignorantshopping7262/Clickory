# Contributing to Clickory

Suggestions, reproducible bug reports, and focused pull requests are welcome.

## Report a problem

Search existing [issues](https://github.com/ignorantshopping7262/Clickory/issues) first. Include the Clickory version, Windows version, relevant settings, steps to reproduce, and expected versus actual behavior. Do not include passwords, personal file paths, screenshots with private data, or sensitive configuration. Use the reporting instructions in [SECURITY.md](SECURITY.md) for security issues.

## Development

1. Fork the repository and create a topic branch.
2. Follow the build instructions in [README.md](README.md).
3. Make the smallest change that addresses the issue. Keep the application dependency-light and avoid adding services, network access beyond the explicit GitHub release check, elevation, or tracking.
4. Use the checked-in `.clang-format` style for C++ files. Use descriptive names and explain non-obvious Windows API or concurrency decisions.
5. Add or update tests, and run the applicable build and test scripts. If a change affects the UI, hotkeys, timers or mouse injection, also exercise the manual checks in [VERIFICATION.md](VERIFICATION.md).
6. Open a pull request describing the change, actual test results, and remaining limitations.

Do not commit compiled executables, local settings, secrets, generated build outputs, or temporary files. Contributions to the application source are accepted under the MIT license.
