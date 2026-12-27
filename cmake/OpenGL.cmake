# The platform supplies OpenGL. GLAD loads its entry points; GLFW lets callers
# create a window and context without coupling the renderer to a window toolkit.
include_guard()
find_package(OpenGL REQUIRED)
find_package(Python3 3.7 REQUIRED COMPONENTS Interpreter)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/libs/glad/glad/__main__.py" OR
   NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/libs/glfw/CMakeLists.txt")
  message(FATAL_ERROR "Run git submodule update --init libs/glad libs/glfw")
endif()

# Generate only OpenGL 3.3 core, using the specification in the pinned checkout.
set(glad_dir "${CMAKE_CURRENT_BINARY_DIR}/glad")
add_custom_command(
  OUTPUT "${glad_dir}/src/glad.c" "${glad_dir}/include/glad/glad.h"
         "${glad_dir}/include/KHR/khrplatform.h"
  COMMAND Python3::Interpreter -B -S -X utf8 -m glad --reproducible --generator=c
          --api=gl=3.3 --profile=core --extensions= --out-path=${glad_dir}
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/libs/glad"
  DEPENDS libs/glad/glad/files/gl.xml libs/glad/glad/files/khrplatform.h
  VERBATIM
)
add_library(glad STATIC "${glad_dir}/src/glad.c")
target_include_directories(glad PUBLIC "${glad_dir}/include")
target_link_libraries(glad PUBLIC OpenGL::GL ${CMAKE_DL_LIBS})
add_library(OpenGL::Loader ALIAS glad)

# Use X11 by default on Linux, like the screen capture backend.
set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "Build GLFW's Wayland backend")
set(GLFW_BUILD_DOCS OFF)
set(GLFW_INSTALL OFF)
add_subdirectory(libs/glfw EXCLUDE_FROM_ALL)
target_compile_definitions(glfw INTERFACE GLFW_INCLUDE_NONE)
