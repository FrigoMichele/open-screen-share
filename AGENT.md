# OpenScreenShare contributor guidelines

## Repository structure

Use the exact class name, including capitalization, as the base filename. For example, use `BoundedQueue.h`, not `bounded_queue.h`. When renaming a file, update its includes and CMake references in the same change.

| Path | Purpose |
| --- | --- |
| `include/<ClassName>.h` | Class declarations and header-only template implementations. |
| `src/<ClassName>.cpp` | Class implementation when a separate source file is needed. |
| `src/main.cpp` | Application entry point. |
| `tests/<class_name>_test.cpp` | GoogleTest cases for the class. |
| `example//<class_name>_test.cpp` | Standalone executable demonstrating the class. |
| `libs/` | Third-party libraries. |
| `build/` | Generated build files and binaries. Do not commit them. |
| `CMakeLists.txt` | Build targets and dependencies for the application, tests, and examples. |
| `.clang-format` | C++ formatting rules. |
| `README.md`, `REQUIRMENTS.md`, `ARCHITECTURE.md` | Project overview (for user), requirements, and component design. |

## C++ guidelines

- Implement the application in C++.
- Support multiple platforms (Windows, Linux and macOS are the proposed targets);
- Follow the [Google C++ Style Guide](https://google.github.io/styleguide/cppguide.html) and format code with the repository’s `.clang-format` file.
- Place the opening brace of every scope on its own line (Allman style), even for short definitions.
- Use these naming conventions:
  - Use `PascalCase` for classes (e.g., `BoundedQueue`).
  - Use `open_screen_share` as the project namespace.
  - Use scoped enums (`enum class`) with names derived from the project name, such as `OpenScreenShareMode` for `Transmit` and `Receive`.
  - Never use `using namespace` for the standard library or any third-party library, including in tests and examples. Qualify names explicitly (e.g., `std::unique_ptr`, `testing::Test`).
  - Use `snake_case` for variables (e.g., `frame_count`).
  - Use `camelCase` for functions and methods (e.g., `tryPop()`).
  - Prefix non-static data members with `m_` (e.g., `m_capacity`) and static data members with `s_` (e.g., `s_instance_count`).Prefix global variables with `g_` (e.g., `g_frame_count`) and c_ for constant;
- Keep the implementation and configuration minimal;
- Keep code human readbale, however the priority is efficency (if cannot be easy use a short comment to explain);
- Add comment for each class and method (in the header) and for each code chunk in .cpp file;
- To handle the faulure use early return strategy retunring a boolean (if possible) with a log line. Also returning invalid size or erro code is ok;
- For each class implement gtest (describe each gtest fuction with a small comment)
- For each class add a executable example to test it simulating input and/or output. Put the example in the example folder

## CMakeLists.txt guidelines

Compile project sources directly into each executable that needs them. Do not use `add_library()` for project code, including `INTERFACE` or `OBJECT` libraries. Link external dependencies directly to the executables that use them.

After `cmake_minimum_required()`, `project()`, and build options, use the following sections in order. Start each section with its own comment line:

1. `# Dependencies` — Put all `find_package()` calls here, before any targets. Guard test-only packages such as GoogleTest with `if(BUILD_TESTING)`.
2. `# Main application` — Define `OpenScreenShare` with `add_executable()` using `src/main.cpp` and the required project sources.
3. `# Examples` — Use a separate `add_executable()` for each example with its own `main()`.
4. `# Tests` — Under `if(BUILD_TESTING)`, call `enable_testing()`, create one `add_executable()` per test file, and register each executable with `add_test()`.
