#include <GLFW/glfw3.h>
#include <glad/glad.h>
#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <optional>
#include <thread>
#include <utility>

#include "BoundedQueue.h"
#include "VideoRenderer.h"

namespace open_screen_share
{
namespace
{

// Construction and disposal without initialization do not require a context.
TEST(VideoRendererQueueTest, DoesNotConsumeBeforeInitialization)
{
  BoundedQueue<FramePtr> queue(1);
  queue.push(FramePtr(av_frame_alloc()));
  VideoRenderer renderer(queue);
  EXPECT_FALSE(renderer.update());
  renderer.dispose();
  EXPECT_FALSE(renderer.initialize());
  EXPECT_FALSE(renderer.update());
  EXPECT_TRUE(queue.tryPop());
}

// Generate software video frames with real FFmpeg padding and buffer ownership.
FramePtr makeFrame(AVPixelFormat format, int size)
{
  FramePtr frame(av_frame_alloc());
  if (!frame)
  {
    return nullptr;
  }
  frame->width = frame->height = size;
  frame->format = format;
  if (av_frame_get_buffer(frame.get(), 32) < 0)
  {
    return nullptr;
  }
  return frame;
}

using Pixel = std::array<std::uint8_t, 4>;

// Read the actual back buffer before presentation, in OpenGL coordinates.
Pixel readPixel(int x, int y)
{
  Pixel pixel{};
  glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
  return pixel;
}

// The test, not the renderer, owns the hidden window and its current context.
class VideoRendererTest : public testing::Test
{
 protected:
  void SetUp() override
  {
    if (!glfwInit())
    {
      GTEST_SKIP() << "No window system available";
    }
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    m_window = glfwCreateWindow(64, 64, "Renderer test", nullptr, nullptr);
    if (!m_window)
    {
      GTEST_SKIP() << "No OpenGL 3.3 context available";
    }
    glfwMakeContextCurrent(m_window);
    ASSERT_TRUE(gladLoadGL());
    ASSERT_TRUE(GLAD_GL_VERSION_3_3);
    glViewport(0, 0, 2, 2);
  }

  void TearDown() override
  {
    if (m_window)
    {
      glfwDestroyWindow(m_window);
    }
    glfwTerminate();
  }

  GLFWwindow* m_window = nullptr;
};

// Initialize once, poll once per update and never poll after disposal.
TEST_F(VideoRendererTest, PollsOnceAndStopsUsingQueueAfterDisposal)
{
  struct EmptyQueue : QueueOutput<FramePtr>
  {
    std::optional<FramePtr> tryPop() override
    {
      ++m_count;
      return std::nullopt;
    }

    int m_count = 0;
  } queue;

  VideoRenderer renderer(queue);
  ASSERT_TRUE(renderer.initialize());
  EXPECT_FALSE(renderer.initialize());
  EXPECT_EQ(queue.m_count, 0);
  EXPECT_FALSE(renderer.update());
  EXPECT_EQ(queue.m_count, 1);
  Disposable& component = renderer;
  component.dispose();
  component.dispose();
  EXPECT_FALSE(renderer.update());
  EXPECT_EQ(queue.m_count, 1);
}

// Consume a malformed entry without trying to read absent planes or draw.
TEST_F(VideoRendererTest, RejectsNullAndIncompleteFrames)
{
  BoundedQueue<FramePtr> queue(2);
  VideoRenderer renderer(queue);
  ASSERT_TRUE(renderer.initialize());
  queue.push(nullptr);
  FramePtr incomplete(av_frame_alloc());
  ASSERT_TRUE(incomplete);
  incomplete->format = AV_PIX_FMT_YUV420P;
  incomplete->width = incomplete->height = 2;
  queue.push(std::move(incomplete));
  EXPECT_FALSE(renderer.update());
  EXPECT_FALSE(renderer.update());
  EXPECT_FALSE(queue.tryPop());
}

// Transfer the context to a worker and release GL resources before detaching.
TEST_F(VideoRendererTest, RendersOnDedicatedThread)
{
  BoundedQueue<FramePtr> queue(1);
  FramePtr frame = makeFrame(AV_PIX_FMT_RGBA, 1);
  ASSERT_TRUE(frame);
  const Pixel expected{255, 0, 255, 255};
  std::memcpy(frame->data[0], expected.data(), expected.size());
  queue.push(std::move(frame));
  glfwMakeContextCurrent(nullptr);

  Pixel actual{};
  std::thread render_thread(
      [&]
      {
        glfwMakeContextCurrent(m_window);
        {
          VideoRenderer renderer(queue);
          if (renderer.initialize() && renderer.update())
          {
            actual = readPixel(0, 0);
            glfwSwapBuffers(m_window);
          }
        }
        glfwMakeContextCurrent(nullptr);
      });
  render_thread.join();
  EXPECT_EQ(actual, expected);
  EXPECT_FALSE(queue.tryPop());
}

// Verify FIFO, BGRA channel order, padded rows, orientation and frame lifetime.
TEST_F(VideoRendererTest, DrawsOneFrameAndReleasesItBeforeReturning)
{
  BoundedQueue<FramePtr> queue(2);
  VideoRenderer renderer(queue);
  ASSERT_TRUE(renderer.initialize());
  FramePtr first = makeFrame(AV_PIX_FMT_BGRA, 2);
  FramePtr second = makeFrame(AV_PIX_FMT_RGBA, 1);
  ASSERT_TRUE(first && second);
  const std::uint8_t top[] = {0, 0, 255, 255, 0, 255, 0, 255};
  const std::uint8_t bottom[] = {255, 0, 0, 255, 255, 255, 255, 255};
  std::memcpy(first->data[0], top, sizeof(top));
  std::memcpy(first->data[0] + first->linesize[0], bottom, sizeof(bottom));
  std::memset(second->data[0], 0, 4);
  AVBufferRef* buffer = av_buffer_ref(first->buf[0]);
  ASSERT_NE(buffer, nullptr);
  queue.push(std::move(first));
  queue.push(std::move(second));

  // Both triangles must be filled, with FFmpeg's top row at the top.
  EXPECT_TRUE(renderer.update());
  EXPECT_EQ(av_buffer_get_ref_count(buffer), 1);
  av_buffer_unref(&buffer);
  EXPECT_EQ(readPixel(0, 1), (Pixel{255, 0, 0, 255}));
  EXPECT_EQ(readPixel(1, 1), (Pixel{0, 255, 0, 255}));
  EXPECT_EQ(readPixel(0, 0), (Pixel{0, 0, 255, 255}));
  EXPECT_EQ(readPixel(1, 0), (Pixel{255, 255, 255, 255}));

  // Resize the texture, then check an empty update leaves the target alone.
  ASSERT_TRUE(renderer.update());
  EXPECT_EQ(readPixel(0, 0), (Pixel{0, 0, 0, 255}));
  glClearColor(0, 1, 0, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  EXPECT_FALSE(renderer.update());
  EXPECT_EQ(readPixel(0, 0), (Pixel{0, 255, 0, 255}));
  renderer.dispose();
  renderer.dispose();
  EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

// The caller's bound pixel buffer and active texture must not affect upload.
TEST_F(VideoRendererTest, PreservesUnpackStateForPaddedRgb)
{
  BoundedQueue<FramePtr> queue(1);
  VideoRenderer renderer(queue);
  ASSERT_TRUE(renderer.initialize());
  FramePtr frame = makeFrame(AV_PIX_FMT_RGB24, 2);
  ASSERT_TRUE(frame);
  const std::uint8_t row[] = {255, 0, 0, 0, 255, 0};
  std::memcpy(frame->data[0], row, sizeof(row));
  std::memcpy(frame->data[0] + frame->linesize[0], row, sizeof(row));
  queue.push(std::move(frame));

  // Deliberately leave non-default pixel transfer settings on the context.
  GLuint sampler, buffer;
  glGenSamplers(1, &sampler);
  glBindSampler(0, sampler);
  glGenBuffers(1, &buffer);
  glBindBuffer(GL_PIXEL_UNPACK_BUFFER, buffer);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 8);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, 12);
  glPixelStorei(GL_UNPACK_SKIP_ROWS, 1);
  glPixelStorei(GL_UNPACK_SKIP_PIXELS, 2);
  glActiveTexture(GL_TEXTURE1);
  EXPECT_TRUE(renderer.update());
  EXPECT_EQ(readPixel(0, 1), (Pixel{255, 0, 0, 255}));
  EXPECT_EQ(readPixel(1, 0), (Pixel{0, 255, 0, 255}));

  GLint value;
  glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &value);
  EXPECT_EQ(value, static_cast<GLint>(buffer));
  glGetIntegerv(GL_UNPACK_ALIGNMENT, &value);
  EXPECT_EQ(value, 8);
  glGetIntegerv(GL_UNPACK_ROW_LENGTH, &value);
  EXPECT_EQ(value, 12);
  glGetIntegerv(GL_UNPACK_SKIP_ROWS, &value);
  EXPECT_EQ(value, 1);
  glGetIntegerv(GL_UNPACK_SKIP_PIXELS, &value);
  EXPECT_EQ(value, 2);
  glGetIntegerv(GL_ACTIVE_TEXTURE, &value);
  EXPECT_EQ(value, GL_TEXTURE1);
  glActiveTexture(GL_TEXTURE0);
  glGetIntegerv(GL_SAMPLER_BINDING, &value);
  EXPECT_EQ(value, static_cast<GLint>(sampler));
  glDeleteSamplers(1, &sampler);
  glDeleteBuffers(1, &buffer);
}

// Convert a typical decoded AV1 format and update the same texture twice.
TEST_F(VideoRendererTest, ConvertsPaddedPlanarVideo)
{
  BoundedQueue<FramePtr> queue(1);
  VideoRenderer renderer(queue);
  ASSERT_TRUE(renderer.initialize());
  for (int luma : {235, 16})
  {
    FramePtr frame = makeFrame(AV_PIX_FMT_YUV420P, 2);
    ASSERT_TRUE(frame);
    frame->color_range = AVCOL_RANGE_MPEG;
    std::memset(frame->data[0], luma, 2);
    std::memset(frame->data[0] + frame->linesize[0], luma, 2);
    frame->data[1][0] = frame->data[2][0] = 128;
    queue.push(std::move(frame));
    ASSERT_TRUE(renderer.update());
    const auto pixel = readPixel(0, 0);
    for (int i = 0; i < 3; ++i)
    {
      EXPECT_NEAR(pixel[i], luma == 235 ? 255 : 0, 3);
    }
  }
}

// Negative strides must not invert the displayed image or retain input storage.
TEST_F(VideoRendererTest, HandlesBottomUpPixels)
{
  BoundedQueue<FramePtr> queue(1);
  VideoRenderer renderer(queue);
  ASSERT_TRUE(renderer.initialize());
  FramePtr frame = makeFrame(AV_PIX_FMT_RGBA, 2);
  ASSERT_TRUE(frame);
  std::memset(frame->data[0], 0, 8);
  frame->data[0] += frame->linesize[0];
  frame->linesize[0] *= -1;
  std::memset(frame->data[0], 255, 8);
  queue.push(std::move(frame));
  ASSERT_TRUE(renderer.update());
  EXPECT_EQ(readPixel(0, 1), (Pixel{255, 255, 255, 255}));
  EXPECT_EQ(readPixel(0, 0), (Pixel{0, 0, 0, 255}));
}

}  // namespace
}  // namespace open_screen_share
