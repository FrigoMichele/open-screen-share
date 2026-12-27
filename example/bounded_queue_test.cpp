#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <memory>
#include <random>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#endif

#include "BoundedQueue.h"
#include "QueueInput.h"
#include "QueueOutput.h"

namespace
{

// Only set a lock-free flag in the signal handler. The main thread owns cleanup.
static_assert(std::atomic<bool>::is_always_lock_free);
std::atomic<bool> g_stop_requested{false};

void handleInterrupt(int)
{
  g_stop_requested.store(true);
}

// Each thread independently samples a new delay for every poll.
int waitForNextPoll()
{
  constexpr int c_base_ms = 20;
  constexpr int c_jitter_ms = 20;
  thread_local std::mt19937 generator(std::random_device{}());
  std::uniform_int_distribution<int> jitter(-c_jitter_ms, c_jitter_ms);
  const int delay_ms = c_base_ms + jitter(generator);
  std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms));
  return delay_ms;
}

}  // namespace

int main()
{
  // Register Ctrl+C before starting either worker.
  if (std::signal(SIGINT, handleInterrupt) == SIG_ERR)
  {
    std::fprintf(stderr, "Could not register the Ctrl+C handler\n");
    return 1;
  }
#ifdef _WIN32
  // Windows launchers can pass down a flag that ignores Ctrl+C.
  if (!SetConsoleCtrlHandler(nullptr, FALSE))
  {
    std::fprintf(stderr, "Could not enable console Ctrl+C events\n");
    return 1;
  }
#endif
  std::puts("Press Ctrl+C to stop capture and drain the queue.");

  // Use move-only frame IDs in place of video buffers.
  using FrameId = unsigned long long;
  using Frame = std::unique_ptr<FrameId>;
  constexpr int c_capacity = 3;
  open_screen_share::BoundedQueue<Frame> queue(c_capacity);
  open_screen_share::QueueInput<Frame>& input = queue;
  open_screen_share::QueueOutput<Frame>& output = queue;
  std::atomic<bool> capture_done{false};
  FrameId captured_count = 0;
  FrameId last_played = 0;
  FrameId played_count = 0;

  // Capture one frame per tick, using only the input interface.
  std::thread capture(
      [&input, &captured_count]
      {
        while (true)
        {
          const int delay_ms = waitForNextPoll();
          if (g_stop_requested.load())
          {
            return;
          }
          input.push(std::make_unique<FrameId>(++captured_count));
          std::printf("Capture  (%2d ms): frame %llu\n", delay_ms,
                      captured_count);
        }
      });

  // Poll once per playback tick, even when capture is ahead.
  std::thread playback(
      [&output, &capture_done, &last_played, &played_count]
      {
        while (true)
        {
          const int delay_ms = waitForNextPoll();
          // Check completion before popping so we cannot miss the final push.
          const bool done = capture_done.load();
          auto frame = output.tryPop();
          if (!frame)
          {
            if (done)
            {
              return;
            }
            std::printf("Playback (%2d ms): empty\n", delay_ms);
            continue;
          }

          // Overflow can skip frames, but playback must stay in order.
          if (!*frame || **frame <= last_played)
          {
            std::fprintf(stderr, "Invalid frame after frame %llu\n",
                         last_played);
            g_stop_requested.store(true);
            return;
          }
          last_played = **frame;
          ++played_count;
          std::printf("Playback (%2d ms): frame %llu\n", delay_ms, last_played);
        }
      });

  // After Ctrl+C, let playback drain the queue before destroying it.
  capture.join();
  capture_done.store(true);
  playback.join();
  if (last_played != captured_count)
  {
    std::fprintf(stderr, "Expected final frame %llu\n", captured_count);
    return 1;
  }
  std::printf("Captured: %llu, played: %llu, dropped: %llu\n", captured_count,
              played_count, captured_count - played_count);
  return 0;
}
