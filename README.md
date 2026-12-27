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
