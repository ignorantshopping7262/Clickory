# Third-party notices

Clickory's own application source is MIT-licensed. Its release executable is built with the Debian-packaged GNU MinGW-w64 toolchain and statically links compiler startup/runtime components. No separately installed third-party DLL is required.

- GNU GCC 14.2.0 runtime libraries: [source](https://gcc.gnu.org/releases.html), [GPL v3](LICENSES/GPL-3.0.txt), and [GCC Runtime Library Exception 3.1](LICENSES/GCC-exception-3.1.txt).
- MinGW-w64 12.0.0: [source](https://www.mingw-w64.org/), [copyright and license notices from the Debian package](LICENSES/MinGW-w64.txt).
- Windows system libraries are provided by Windows. The separate MSVC build uses its compiler's static runtime.

The checked-in icon is artwork made from geometric shapes for this project. Its optional generation script uses Pillow, but neither the application nor the normal build requires Pillow.
