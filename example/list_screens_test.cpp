#include <cstdio>

#if defined(_WIN32)
#include <windows.h>

#include <cinttypes>
#elif defined(__APPLE__)
#include <CoreGraphics/CoreGraphics.h>

#include <cstdint>
#include <vector>
#elif defined(__linux__)
#include <xcb/xcb.h>

#include <cstdlib>
#include <string>
#endif

#if defined(_WIN32)
namespace
{

// Use the window handle so duplicate titles still have distinct capture IDs.
BOOL CALLBACK printWindow(HWND window, LPARAM)
{
  RECT area;
  char title[512];
  if (!IsWindowVisible(window) || IsIconic(window) ||
      !GetClientRect(window, &area) || IsRectEmpty(&area) ||
      !GetWindowTextA(window, title, sizeof(title)))
  {
    return TRUE;
  }

  // Keep the description on one line, separate from the copyable ID.
  for (char* ch = title; *ch; ++ch)
  {
    if (static_cast<unsigned char>(*ch) < ' ')
    {
      *ch = ' ';
    }
  }
  std::printf("hwnd=%" PRIuPTR "\t%s\n",
              reinterpret_cast<std::uintptr_t>(window), title);
  return TRUE;
}

}  // namespace
#endif

int main()
{
#if defined(_WIN32)
  // gdigrab exposes all monitors as one desktop, plus individual windows.
  const int count = GetSystemMetrics(SM_CMONITORS);
  std::printf("desktop\tEntire desktop (%d monitor%s)\n", count,
              count == 1 ? "" : "s");
  if (!EnumWindows(printWindow, 0))
  {
    std::fprintf(stderr, "Could not enumerate windows\n");
    return 1;
  }
#elif defined(__APPLE__)
  // AVFoundation's screen names avoid guessing how many cameras come first.
  std::uint32_t count = 0;
  if (CGGetActiveDisplayList(0, nullptr, &count) != kCGErrorSuccess || !count)
  {
    std::fprintf(stderr, "No active displays found\n");
    return 1;
  }
  std::vector<CGDirectDisplayID> displays(count);
  if (CGGetActiveDisplayList(count, displays.data(), &count) != kCGErrorSuccess)
  {
    std::fprintf(stderr, "Could not enumerate displays\n");
    return 1;
  }
  for (std::uint32_t i = 0; i < count; ++i)
  {
    std::printf("Capture screen %u:none\t%zux%zu\n", i,
                CGDisplayPixelsWide(displays[i]),
                CGDisplayPixelsHigh(displays[i]));
  }
#elif defined(__linux__)
  // Enumerate the X screens that x11grab can address on the current server.
  const char* display = std::getenv("DISPLAY");
  if (!display || !*display)
  {
    std::fprintf(stderr, "DISPLAY is not set; x11grab requires X11\n");
    return 1;
  }
  xcb_connection_t* connection = xcb_connect(display, nullptr);
  if (xcb_connection_has_error(connection))
  {
    std::fprintf(stderr, "Cannot connect to X display %s\n", display);
    xcb_disconnect(connection);
    return 1;
  }

  // Replace only the optional .screen suffix, preserving dots in hostnames.
  std::string server(display);
  const auto dot = server.find('.', server.rfind(':'));
  if (dot != std::string::npos)
  {
    server.resize(dot);
  }
  auto screens = xcb_setup_roots_iterator(xcb_get_setup(connection));
  for (int i = 0; screens.rem; ++i)
  {
    std::printf("%s.%d\t%dx%d\n", server.c_str(), i,
                screens.data->width_in_pixels, screens.data->height_in_pixels);
    xcb_screen_next(&screens);
  }
  xcb_disconnect(connection);
#endif
  return 0;
}
