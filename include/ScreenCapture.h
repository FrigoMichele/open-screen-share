#ifndef OPEN_SCREEN_SHARE_INCLUDE_SCREEN_CAPTURE_H_
#define OPEN_SCREEN_SHARE_INCLUDE_SCREEN_CAPTURE_H_

#include <atomic>
#include <string>
#include <thread>

#include "Disposable.h"
#include "FramePtr.h"
#include "QueueInput.h"

struct AVCodecContext;
struct AVFormatContext;
struct AVPacket;

namespace open_screen_share
{

// Sole producer of uncompressed frames for a caller-owned raw-frame queue.
class ScreenCapture final : public Disposable
{
 public:
  // Bind the caller-owned queue without opening the device or starting capture.
  explicit ScreenCapture(QueueInput<FramePtr>* const queue);

  // Stop and join the worker if the owner has not already done so.
  ~ScreenCapture() override;

  // Open the device on the owner thread, then start capture. Returns false
  // on startup failure or if the previous session has not been disposed.
  bool initialize(const std::string& screen_id);

  // Stop and join on the owner thread. Keep the queue alive until this returns.
  void dispose() override;

 private:
  // Capture frames until shutdown, EOF or failure.
  void threadUpdate();

  // Prepare the platform device and the decoder for its video packets.
  bool open(const std::string& screen_id);

  // Push exactly one frame, or return false on shutdown, EOF or failure.
  bool getFrame();

  QueueInput<FramePtr>* const m_queue;
  AVFormatContext* m_input = nullptr;
  AVCodecContext* m_decoder = nullptr;
  AVPacket* m_packet = nullptr;
  int m_video_stream = -1;
  std::atomic<bool> m_stop_requested{false};
  std::thread m_thread;
};

}  // namespace open_screen_share

#endif  // OPEN_SCREEN_SHARE_INCLUDE_SCREEN_CAPTURE_H_
