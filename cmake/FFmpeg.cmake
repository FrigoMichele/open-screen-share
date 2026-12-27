# Link FFmpeg::FFmpeg to use the installed libraries or build the pinned submodule.
include_guard()
set(FFMPEG_ROOT "" CACHE PATH "Use an installed FFmpeg prefix instead of libs/ffmpeg")

if(NOT FFMPEG_ROOT)
  # FFmpeg uses configure and GNU Make regardless of the CMake generator.
  include(ExternalProject)
  set(ffmpeg_source "${CMAKE_CURRENT_SOURCE_DIR}/libs/ffmpeg")
  if(NOT EXISTS "${ffmpeg_source}/configure")
    message(FATAL_ERROR "Run git submodule update --init libs/ffmpeg or set FFMPEG_ROOT")
  endif()
  find_program(FFMPEG_SH sh)
  find_program(FFMPEG_MAKE NAMES gmake make)
  if(NOT FFMPEG_SH OR NOT FFMPEG_MAKE)
    message(FATAL_ERROR "Building libs/ffmpeg requires sh and GNU Make (MSYS2 on Windows), or set FFMPEG_ROOT")
  endif()

  # Enable only the platform's capture device and the virtual device for tests.
  if(WIN32)
    set(ffmpeg_platform --enable-indev=gdigrab --shlibdir=${CMAKE_BINARY_DIR}/bin)
  elseif(APPLE)
    set(ffmpeg_platform --enable-indev=avfoundation)
  else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(XCB REQUIRED xcb)
    set(ffmpeg_platform --enable-indev=xcbgrab --enable-libxcb --enable-rpath)
  endif()

  set(FFMPEG_ROOT "${CMAKE_BINARY_DIR}/ffmpeg-install")
  # CMake validates imported include directories before the build runs.
  file(MAKE_DIRECTORY "${FFMPEG_ROOT}/include")
  ExternalProject_Add(ffmpeg
    SOURCE_DIR "${ffmpeg_source}"
    INSTALL_DIR "${FFMPEG_ROOT}"
    CONFIGURE_COMMAND "${FFMPEG_SH}" <SOURCE_DIR>/configure --prefix=<INSTALL_DIR>
      --enable-shared --disable-static --disable-programs --disable-doc --disable-debug
      --disable-everything --disable-x86asm --disable-swscale --disable-swresample
      --enable-decoder=bmp,rawvideo,wrapped_avframe --enable-indev=lavfi
      --enable-filter=testsrc,setpts ${ffmpeg_platform}
    BUILD_COMMAND "${FFMPEG_MAKE}" -j4
    INSTALL_COMMAND "${FFMPEG_MAKE}" install-libs install-headers
  )
elseif(WIN32)
  # An installed FFmpeg keeps its DLLs in bin/ instead of next to our executables.
  foreach(component avdevice avformat avcodec avutil avfilter swscale swresample postproc)
    file(GLOB dlls "${FFMPEG_ROOT}/bin/${component}-*.dll")
    if(dlls)
      file(COPY ${dlls} DESTINATION "${CMAKE_BINARY_DIR}/bin")
    endif()
  endforeach()
endif()

# Expose the external libraries and their build order to every consumer.
add_library(FFmpeg::FFmpeg INTERFACE IMPORTED)
if(TARGET ffmpeg)
  add_dependencies(FFmpeg::FFmpeg ffmpeg)
endif()
target_include_directories(FFmpeg::FFmpeg INTERFACE "${FFMPEG_ROOT}/include")
target_link_directories(FFmpeg::FFmpeg INTERFACE "${FFMPEG_ROOT}/lib")
target_link_libraries(FFmpeg::FFmpeg INTERFACE avdevice avformat avcodec avutil)

if(MINGW)
  # Git Bash can put incompatible GCC threading runtimes first on PATH.
  target_link_options(FFmpeg::FFmpeg INTERFACE -static-libgcc -static-libstdc++)
elseif(MSVC)
  # FFmpeg installs MSVC import libraries alongside the DLLs.
  target_link_directories(FFmpeg::FFmpeg INTERFACE "${FFMPEG_ROOT}/bin" "${CMAKE_BINARY_DIR}/bin")
endif()
