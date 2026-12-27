#include <chrono>
#include <cinttypes>
#include <cstdio>
#include <thread>

#include "BoundedQueue.h"
#include "ScreenCapture.h"

int main(int argc, char* argv[])
{
  // Use the same input string that a transmitter would read from screen_id.
  if (argc != 2)
  {
    std::fprintf(stderr, "Usage: %s <screen_id>\n", argv[0]);
    std::fprintf(stderr, "Run list_screens_example to see available IDs.\n");
    return 1;
  }

  // Simulate the compression stage by consuming ten frames without saving them.
  open_screen_share::BoundedQueue<open_screen_share::FramePtr> queue(3);
  open_screen_share::ScreenCapture capture(&queue);
  if (!capture.initialize(argv[1]))
  {
    return 1;
  }

  // Give up if the device stops delivering frames after initialization.
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(10);
  for (int count = 0; count < 10;)
  {
    auto item = queue.tryPop();
    if (!item)
    {
      if (std::chrono::steady_clock::now() >= deadline)
      {
        std::fprintf(stderr, "Timed out waiting for screen frames\n");
        return 1;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
      continue;
    }

    // Timestamps use the input device's time base.
    const AVFrame& frame = **item;
    std::printf("%dx%d format=%d pts=%" PRId64 " time_base=%d/%d\n",
                frame.width, frame.height, frame.format, frame.pts,
                frame.time_base.num, frame.time_base.den);
    ++count;
  }
  capture.dispose();
  return 0;
}
