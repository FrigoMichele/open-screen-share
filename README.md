# OpenScreenShare

## How to use it

### Build

#### Dependencies

- CMake 3.16 or newer
- A C++17 compiler with thread support, such as GCC, Clang, or MSVC
- A build tool such as Make, Ninja, or MSBuild
- GoogleTest (only if `BUILD_TESTING=ON`)

#### Build commands

From the repository root, run:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

### Screen capture

Run `build/bin/list_screens_example` to list capture sources without recording
anything. Copy the first column (before the tab) into `screen_capture_example`
as a single argument. For example, in PowerShell:

```powershell
.\build\bin\list_screens_example.exe
.\build\bin\screen_capture_example.exe "desktop"
```

On Windows, `desktop` includes all monitors. For a single window, copy its
`hwnd=...` ID while the window is open. On Linux, X11 screens may also span
multiple monitors.

`screen_capture_example` prints metadata for ten raw frames without saving or
transmitting them. The same input strings work as YAML `screen_id` values:

| Platform | Device | Example `screen_id` |
| --- | --- | --- |
| Windows | `gdigrab` | `desktop`, `hwnd=123456` or `title=Window Title` |
| Linux (X11) | `x11grab` | `:0.0` |
| macOS | `avfoundation` | `Capture screen 0:none` |

`ScreenCapture capture(&queue)` binds the caller-owned queue without starting
capture. Call `capture.initialize(screen_id)` to open the device and start the
worker. It returns `false` if startup fails. Keep the queue alive until
`capture.dispose()` returns or the capture object is destroyed. Popped frames
retain their own buffers, PTS and time base.
