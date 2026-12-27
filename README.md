# OpenScreenShare

## How to use it

### Build

#### Dependencies

- CMake 3.16 or newer
- C and C++17 compilers with thread support, such as GCC, Clang, or MSVC
- A build tool such as Make, Ninja, or MSBuild
- Python 3.7+ to generate GLAD from the bundled OpenGL specification
- OpenGL 3.3 core and development files (on Linux also install X11/XCB headers and `pkg-config`)
- A POSIX shell and GNU Make to build FFmpeg (MSYS2 on Windows), or configure with
  `-DFFMPEG_ROOT=/path/to/ffmpeg` for a shared FFmpeg 8 installation with `libswscale`
- GoogleTest (only if `BUILD_TESTING=ON`)

#### Build commands

From the repository root, run:

```sh
git -c core.autocrlf=false submodule update --init --recursive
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

### Video rendering

Use the same `screen_id` to preview a local capture in a GLFW window. For
example, choose a window from the list and replace `123456` with its handle:

```powershell
.\build\bin\list_screens_example.exe
.\build\bin\video_renderer_example.exe "hwnd=123456"
```

Press **Esc** or close the preview to stop. The example uses raw capture frames
in place of decoder output; it does not transmit or save video.

The main thread handles GLFW window events. A dedicated render thread makes
the OpenGL context current, calls `VideoRenderer::initialize()`, and swaps
buffers only when `update()` draws a frame. It destroys the renderer before
releasing the context. The main thread joins it before destroying the window.

The OpenGL tests use a hidden window and skip when a display or OpenGL 3.3
context is unavailable.
