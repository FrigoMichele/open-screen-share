cmake_minimum_required(VERSION 3.16)
project(OpenScreenShare LANGUAGES C CXX)

option(BUILD_TESTING "Build GoogleTest executables" OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Keep executables in bin/ without Debug or Release subfolders on multi-config generators.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}/bin>")

# Dependencies
find_package(Threads REQUIRED)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(XCB REQUIRED IMPORTED_TARGET xcb)
endif()
if(BUILD_TESTING)
  find_package(GTest REQUIRED)
endif()
include(cmake/FFmpeg.cmake)
include(cmake/OpenGL.cmake)

# Main application
add_executable(OpenScreenShare src/main.cpp src/ScreenCapture.cpp src/VideoRenderer.cpp)
target_include_directories(OpenScreenShare PRIVATE include)
target_link_libraries(OpenScreenShare PRIVATE Threads::Threads FFmpeg::FFmpeg OpenGL::Loader)

# Examples
add_executable(bounded_queue_example example/bounded_queue_test.cpp)
target_include_directories(bounded_queue_example PRIVATE include)
target_link_libraries(bounded_queue_example PRIVATE Threads::Threads)

add_executable(list_screens_example example/list_screens_test.cpp)
if(WIN32)
  target_link_libraries(list_screens_example PRIVATE user32)
elseif(APPLE)
  target_link_libraries(list_screens_example PRIVATE "-framework CoreGraphics")
else()
  target_link_libraries(list_screens_example PRIVATE PkgConfig::XCB)
endif()

add_executable(screen_capture_example example/screen_capture_test.cpp src/ScreenCapture.cpp)
target_include_directories(screen_capture_example PRIVATE include)
target_link_libraries(screen_capture_example PRIVATE Threads::Threads FFmpeg::FFmpeg)

add_executable(video_renderer_example example/video_renderer_test.cpp
  src/ScreenCapture.cpp src/VideoRenderer.cpp)
target_include_directories(video_renderer_example PRIVATE include)
target_link_libraries(video_renderer_example PRIVATE Threads::Threads FFmpeg::FFmpeg OpenGL::Loader glfw)

# Tests
if(BUILD_TESTING)
  enable_testing()
  add_executable(bounded_queue_test tests/bounded_queue_test.cpp)
  target_include_directories(bounded_queue_test PRIVATE include)
  target_link_libraries(bounded_queue_test PRIVATE Threads::Threads GTest::Main)
  add_test(NAME bounded_queue_test COMMAND bounded_queue_test)

  add_executable(screen_capture_test tests/screen_capture_test.cpp src/ScreenCapture.cpp)
  target_include_directories(screen_capture_test PRIVATE include)
  target_compile_definitions(screen_capture_test PRIVATE OPEN_SCREEN_SHARE_CAPTURE_BACKEND="lavfi")
  target_link_libraries(screen_capture_test PRIVATE Threads::Threads FFmpeg::FFmpeg GTest::Main)
  add_test(NAME screen_capture_test COMMAND screen_capture_test)
  set_tests_properties(screen_capture_test PROPERTIES TIMEOUT 20)

  add_executable(video_renderer_test tests/video_renderer_test.cpp src/VideoRenderer.cpp)
  target_include_directories(video_renderer_test PRIVATE include)
  target_link_libraries(video_renderer_test PRIVATE Threads::Threads FFmpeg::FFmpeg OpenGL::Loader glfw GTest::Main)
  add_test(NAME video_renderer_test COMMAND video_renderer_test)
endif()
