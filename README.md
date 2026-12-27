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

`build/bin/screen_capture_example <screen_id>` prints metadata for ten raw
frames without saving or transmitting them. Pass the FFmpeg input string
unchanged, as you would for the YAML `screen_id` value:

| Platform | Device | Example `screen_id` |
| --- | --- | --- |
| Windows | `gdigrab` | `desktop` or `title=Window Title` |
| Linux (X11) | `x11grab` | `:0.0` or the value of `$DISPLAY` |
| macOS | `avfoundation` | `1:none` if device 1 is the screen; check the device list first |

`ScreenCapture capture(&queue)` binds the caller-owned queue without starting
capture. Call `capture.initialize(screen_id)` to open the device and start the
worker. It returns `false` if startup fails. Keep the queue alive until
`capture.dispose()` returns or the capture object is destroyed. Popped frames
retain their own buffers, PTS and time base.
