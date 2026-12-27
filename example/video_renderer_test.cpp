#include <GLFW/glfw3.h>
#include <glad/glad.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>

#include "BoundedQueue.h"
#include "ScreenCapture.h"
#include "VideoRenderer.h"

namespace
{

// Publish both dimensions together when the main thread processes a resize.
struct FramebufferSize
{
  int m_width;
  int m_height;
};

// GLFW restricts framebuffer size queries to the main thread.
FramebufferSize framebufferSize(GLFWwindow* window)
{
  FramebufferSize size{};
  glfwGetFramebufferSize(window, &size.m_width, &size.m_height);
  return size;
}

// Run the entire renderer lifetime with the context current on this thread.
bool render(GLFWwindow* window,
            open_screen_share::QueueOutput<open_screen_share::FramePtr>& queue,
            const std::atomic<FramebufferSize>& size,
            const std::atomic<bool>& stop)
{
  open_screen_share::VideoRenderer renderer(queue);
  if (!renderer.initialize())
  {
    return false;
  }
  glfwSwapInterval(1);
  while (!stop.load())
  {
    const auto viewport = size.load();
    if (viewport.m_width && viewport.m_height)
    {
      glViewport(0, 0, viewport.m_width, viewport.m_height);
      if (renderer.update())
      {
        glfwSwapBuffers(window);
        continue;
      }
    }
    // Avoid spinning while minimized or waiting for the next decoded frame.
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  return true;
}

// Stand in for a decoder with raw frames from the selected local screen.
bool preview(GLFWwindow* window, const char* screen_id)
{
  open_screen_share::BoundedQueue<open_screen_share::FramePtr> queue(3);
  open_screen_share::ScreenCapture capture(&queue);
  if (!capture.initialize(screen_id))
  {
    return false;
  }

  // Only the render thread binds the context. Wake the main thread on failure.
  std::atomic<FramebufferSize> size{framebufferSize(window)};
  std::atomic<bool> stop{false};
  bool success = false;
  std::thread render_thread(
      [&]
      {
        glfwMakeContextCurrent(window);
        success = glfwGetCurrentContext() == window &&
                  render(window, queue, size, stop);
        glfwMakeContextCurrent(nullptr);
        stop.store(true);
        glfwPostEmptyEvent();
      });

  // Process window events on the main thread and join before teardown.
  while (!stop.load() && !glfwWindowShouldClose(window) &&
         glfwGetKey(window, GLFW_KEY_ESCAPE) != GLFW_PRESS)
  {
    glfwWaitEvents();
    size.store(framebufferSize(window));
  }
  stop.store(true);
  render_thread.join();
  return success;
}

}  // namespace

int main(int argc, char* argv[])
{
  // Only capture a source explicitly selected by the user.
  if (argc != 2)
  {
    std::fprintf(stderr, "Usage: %s <screen_id>\n", argv[0]);
    std::fprintf(stderr, "Run list_screens_example to see available IDs.\n");
    return 1;
  }

  // Request the same core profile on all supported platforms.
  if (!glfwInit())
  {
    std::fprintf(stderr, "Unable to initialize GLFW\n");
    return 1;
  }
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
  GLFWwindow* window =
      glfwCreateWindow(960, 540, "OpenScreenShare preview", nullptr, nullptr);
  if (!window)
  {
    std::fprintf(stderr, "Unable to create an OpenGL 3.3 window\n");
    glfwTerminate();
    return 1;
  }

  // Keep the window alive until the render thread has detached the context.
  const bool success = preview(window, argv[1]);
  glfwDestroyWindow(window);
  glfwTerminate();
  return success ? 0 : 1;
}
