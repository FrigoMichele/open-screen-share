#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <future>
#include <stdexcept>
#include <utility>

#include "BoundedQueue.h"
#include "ScreenCapture.h"

namespace open_screen_share
{
namespace
{

// Observe a fixed number of pushes without consuming frames or polling capture.
class ObservedInput final : public QueueInput<FramePtr>
{
 public:
  // Use a real bounded queue so its overflow policy remains in effect.
  ObservedInput(std::size_t capacity, int expected)
      : m_queue(capacity), m_remaining(expected)
  {
  }

  // Notify the test only after the requested frame has entered the queue.
  void push(FramePtr frame) override
  {
    m_queue.push(std::move(frame));
    if (--m_remaining == 0)
    {
      m_ready.set_value();
    }
  }

  // Bound the wait in case the worker fails to produce enough frames.
  bool waitForFrames()
  {
    return m_ready.get_future().wait_for(std::chrono::seconds(3)) ==
           std::future_status::ready;
  }

  BoundedQueue<FramePtr> m_queue;

 private:
  int m_remaining;
  std::promise<void> m_ready;
};

// Releasing the sole owner of an AVFrame also drops its pixel buffer reference.
TEST(FramePtrTest, ReleasesFrameBuffers)
{
  FramePtr frame(av_frame_alloc());
  ASSERT_TRUE(frame);
  frame->buf[0] = av_buffer_alloc(16);
  ASSERT_NE(frame->buf[0], nullptr);
  AVBufferRef* buffer = av_buffer_ref(frame->buf[0]);
  ASSERT_NE(buffer, nullptr);
  frame.reset();
  EXPECT_EQ(av_buffer_get_ref_count(buffer), 1);
  av_buffer_unref(&buffer);
}

// A finite virtual screen produces five frames without needing a desktop.
TEST(ScreenCaptureTest, QueuesRawFramesWithDeviceTimestamps)
{
  ObservedInput input(6, 5);
  {
    ScreenCapture capture(&input);
    EXPECT_FALSE(input.m_queue.tryPop());
    // A nonzero start and gaps distinguish the source PTS from a frame count.
    ASSERT_TRUE(capture.initialize(
        "testsrc=size=32x24:rate=5:duration=1,setpts=2*PTS+17"));
    ASSERT_TRUE(input.waitForFrames());
  }

  // The queued frames must remain usable after the device and decoder close.
  for (int i = 0; i < 5; ++i)
  {
    auto item = input.m_queue.tryPop();
    ASSERT_TRUE(item && *item);
    const AVFrame& frame = **item;
    EXPECT_EQ(frame.width, 32);
    EXPECT_EQ(frame.height, 24);
    EXPECT_EQ(frame.format, AV_PIX_FMT_RGB24);
    EXPECT_NE(frame.data[0], nullptr);
    EXPECT_NE(frame.buf[0], nullptr);
    EXPECT_EQ(frame.pts, 2 * i + 17);
    EXPECT_EQ(frame.time_base.num, 1);
    EXPECT_EQ(frame.time_base.den, 5);
  }
  EXPECT_FALSE(input.m_queue.tryPop());
}

// The producer never waits for space or overrides the queue's eviction policy.
TEST(ScreenCaptureTest, LeavesNewestFramesOnOverflow)
{
  ObservedInput input(2, 10);
  ScreenCapture capture(&input);
  ASSERT_TRUE(capture.initialize("testsrc=size=16x16:rate=10:duration=1"));
  ASSERT_TRUE(input.waitForFrames());
  capture.dispose();
  for (int pts : {8, 9})
  {
    auto item = input.m_queue.tryPop();
    ASSERT_TRUE(item && *item);
    EXPECT_EQ((*item)->pts, pts);
  }
  EXPECT_FALSE(input.m_queue.tryPop());
}

// Reject a second producer and stop a live one via the disposable interface.
TEST(ScreenCaptureTest, DisposeStopsLiveCaptureAndCanBeRepeated)
{
  ObservedInput input(1, 1);
  ScreenCapture capture(&input);
  Disposable& component = capture;
  component.dispose();
  ASSERT_TRUE(capture.initialize("testsrc=size=16x16"));
  EXPECT_FALSE(capture.initialize("testsrc=size=16x16"));
  ASSERT_TRUE(input.waitForFrames());
  component.dispose();
  EXPECT_TRUE(input.m_queue.tryPop());
  component.dispose();
  EXPECT_FALSE(input.m_queue.tryPop());
}

// A missing destination fails before the device opens.
TEST(ScreenCaptureTest, RejectsNullQueue)
{
  ScreenCapture capture(nullptr);
  EXPECT_FALSE(capture.initialize("testsrc=size=16x16"));
}

// Initialization reports open errors synchronously and permits a retry.
TEST(ScreenCaptureTest, InvalidInputDoesNotLeaveAWorkerBehind)
{
  BoundedQueue<FramePtr> queue(1);
  ScreenCapture capture(&queue);
  EXPECT_FALSE(capture.initialize("not_a_filter"));
  EXPECT_FALSE(queue.tryPop());
  ASSERT_TRUE(capture.initialize("testsrc=size=16x16"));
  capture.dispose();
}

// A queue failure on the producer thread stops capture and still allows a join.
TEST(ScreenCaptureTest, PushesOnWorkerAndStopsOnQueueFailure)
{
  // Only signal once the thread that called push() has actually exited.
  struct FailingInput : QueueInput<FramePtr>
  {
    void push(FramePtr) override
    {
      m_exit.set_value_at_thread_exit();
      throw std::runtime_error("queue unavailable");
    }

    std::promise<void> m_exit;
  } input;

  auto exited = input.m_exit.get_future();
  ScreenCapture capture(&input);
  ASSERT_TRUE(capture.initialize("testsrc=size=16x16"));
  EXPECT_EQ(exited.wait_for(std::chrono::seconds(3)),
            std::future_status::ready);
  capture.dispose();
}

}  // namespace
}  // namespace open_screen_share
