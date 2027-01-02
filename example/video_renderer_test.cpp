#include <GLFW/glfw3.h>
#include <glad/glad.h>

#include <cstdio>

#include "BoundedQueue.h"
#include "ScreenCapture.h"
#include "VideoRenderer.h"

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
  GLFWwindow* window = glfwCreateWindow(960, 540, "OpenScreenShare preview", nullptr, nullptr);
  if (!window)
  {
    std::fprintf(stderr, "Unable to create an OpenGL 3.3 window\n");
    glfwTerminate();
    return 1;
  }

  // Keep the OpenGL context and window events on the main thread.
  glfwMakeContextCurrent(window);
  open_screen_share::BoundedQueue<open_screen_share::FramePtr> queue(3);
  open_screen_share::ScreenCapture capture(&queue);
  open_screen_share::VideoRenderer renderer(queue);
  if (glfwGetCurrentContext() != window || !renderer.initialize() ||
      !capture.initialize(argv[1]))
  {
    renderer.dispose();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 1;
  }

  // Draw each available frame at the current framebuffer size.
  glfwSwapInterval(1);
  while (!glfwWindowShouldClose(window) &&
         glfwGetKey(window, GLFW_KEY_ESCAPE) != GLFW_PRESS)
  {
    int width, height;
    glfwGetFramebufferSize(window, &width, &height);
    if (width && height)
    {
      glViewport(0, 0, width, height);
      if (renderer.update())
      {
        glfwSwapBuffers(window);
        glfwPollEvents();
        continue;
      }
    }
    // Avoid spinning while minimized or waiting for the next frame.
    glfwWaitEventsTimeout(0.002);
  }

  // Release GL resources before destroying the context.
  renderer.dispose();
  capture.dispose();
  glfwDestroyWindow(window);
  glfwTerminate();
  return 0;
}
