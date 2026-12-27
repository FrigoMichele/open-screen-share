cmake_minimum_required(VERSION 3.16)
project(OpenScreenShare LANGUAGES CXX)

option(BUILD_TESTING "Build GoogleTest executables" OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Keep executables in bin/ without Debug or Release subfolders on multi-config generators.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}/bin>")

# Dependencies
find_package(Threads REQUIRED)
if(BUILD_TESTING)
  find_package(GTest REQUIRED)
endif()

# Main application
add_executable(OpenScreenShare src/main.cpp)
target_include_directories(OpenScreenShare PRIVATE include)

# Examples
add_executable(bounded_queue_example example/bounded_queue_test.cpp)
target_include_directories(bounded_queue_example PRIVATE include)
target_link_libraries(bounded_queue_example PRIVATE Threads::Threads)

# Tests
if(BUILD_TESTING)
  enable_testing()
  add_executable(bounded_queue_test tests/bounded_queue_test.cpp)
  target_include_directories(bounded_queue_test PRIVATE include)
  target_link_libraries(bounded_queue_test PRIVATE Threads::Threads GTest::Main)
  add_test(NAME bounded_queue_test COMMAND bounded_queue_test)
endif()
