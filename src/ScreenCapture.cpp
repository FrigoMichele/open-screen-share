#include "ScreenCapture.h"

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <exception>
#include <mutex>
#include <utility>

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavdevice/avdevice.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
}

namespace open_screen_share
{
namespace
{

#if defined(OPEN_SCREEN_SHARE_CAPTURE_BACKEND)
constexpr char c_screen_backend[] = OPEN_SCREEN_SHARE_CAPTURE_BACKEND;
#elif defined(_WIN32)
constexpr char c_screen_backend[] = "gdigrab";
#elif defined(__APPLE__)
constexpr char c_screen_backend[] = "avfoundation";
#elif defined(__linux__)
constexpr char c_screen_backend[] = "x11grab";
#else
#error Unsupported screen capture platform
#endif

// Include FFmpeg's diagnostic when a capture operation fails.
bool captureError(const char* operation, int code)
{
  char message[AV_ERROR_MAX_STRING_SIZE];
  av_strerror(code, message, sizeof(message));
  std::fprintf(stderr, "ScreenCapture: %s: %s\n", operation, message);
  return false;
}

}  // namespace

ScreenCapture::ScreenCapture(QueueInput<FramePtr>* const queue) : m_queue(queue)
{
}

ScreenCapture::~ScreenCapture()
{
  dispose();
}

bool ScreenCapture::initialize(const std::string& screen_id)
{
  // Never start a second producer or open a device without a destination.
  if (!m_queue)
  {
    std::fprintf(stderr, "ScreenCapture: missing output queue\n");
    return false;
  }
  if (m_thread.joinable())
  {
    std::fprintf(stderr, "ScreenCapture: already initialized\n");
    return false;
  }

  // Open synchronously so startup failures are reported directly to the caller.
  m_stop_requested.store(false);
  if (!open(screen_id))
  {
    dispose();
    return false;
  }

  // The worker only needs the fully initialized device and decoder.
  try
  {
    m_thread = std::thread(&ScreenCapture::threadUpdate, this);
  }
  catch (const std::exception& error)
  {
    std::fprintf(stderr, "ScreenCapture: startup: %s\n", error.what());
    dispose();
    return false;
  }
  return true;
}

void ScreenCapture::dispose()
{
  // Interrupt any pending read and wait for the worker to stop.
  m_stop_requested.store(true);
  if (m_thread.joinable())
  {
    m_thread.join();
  }

  // Close on the opening thread, including after a partial initialization.
  av_packet_free(&m_packet);
  avcodec_free_context(&m_decoder);
  avformat_close_input(&m_input);
}

void ScreenCapture::threadUpdate()
{
  // A queue exception must not escape the capture thread.
  try
  {
    while (!m_stop_requested.load() && getFrame())
    {
    }
  }
  catch (const std::exception& error)
  {
    std::fprintf(stderr, "ScreenCapture: %s\n", error.what());
  }
}

bool ScreenCapture::open(const std::string& screen_id)
{
  // Never fall back to probing the screen ID as a file or network URL.
  static std::once_flag s_register_devices;
  std::call_once(s_register_devices, avdevice_register_all);
  const AVInputFormat* device = av_find_input_format(c_screen_backend);
  if (!device)
  {
    return captureError(c_screen_backend, AVERROR_DEMUXER_NOT_FOUND);
  }

  // Allow FFmpeg to interrupt blocking I/O when the owner requests shutdown.
  m_input = avformat_alloc_context();
  if (!m_input)
  {
    return captureError("allocate device context", AVERROR(ENOMEM));
  }
  m_input->interrupt_callback.callback = [](void* opaque) -> int
  {
    return static_cast<ScreenCapture*>(opaque)->m_stop_requested.load();
  };
  m_input->interrupt_callback.opaque = this;
  int result =
      avformat_open_input(&m_input, screen_id.c_str(), device, nullptr);
  if (result < 0)
  {
    return captureError("open screen", result);
  }

  // Screen devices declare their streams at open time. Unpack gdigrab's BMP
  // packets or the other backends' raw video without probing ahead or encoding.
  const AVCodec* codec = nullptr;
  m_video_stream =
      av_find_best_stream(m_input, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
  if (m_video_stream < 0)
  {
    return captureError("find video stream", m_video_stream);
  }
  m_decoder = avcodec_alloc_context3(codec);
  m_packet = av_packet_alloc();
  if (!m_decoder || !m_packet)
  {
    return captureError("allocate decoder or packet", AVERROR(ENOMEM));
  }
  const AVStream* stream = m_input->streams[m_video_stream];
  result = avcodec_parameters_to_context(m_decoder, stream->codecpar);
  if (result < 0)
  {
    return captureError("read video parameters", result);
  }
  m_decoder->pkt_timebase = stream->time_base;
  m_decoder->thread_count = 1;
  result = avcodec_open2(m_decoder, codec, nullptr);
  if (result < 0)
  {
    return captureError("open video decoder", result);
  }
  return true;
}

bool ScreenCapture::getFrame()
{
  FramePtr frame(av_frame_alloc());
  if (!frame)
  {
    return captureError("allocate frame", AVERROR(ENOMEM));
  }

  while (!m_stop_requested.load())
  {
    // Drain any pending output before reading another packet. Keep the PTS in
    // its original units and transfer ownership without copying pixel data.
    int result = avcodec_receive_frame(m_decoder, frame.get());
    if (result == 0)
    {
      frame->time_base = m_decoder->pkt_timebase;
      m_queue->push(std::move(frame));
      return true;
    }
    if (result == AVERROR_EOF)
    {
      return false;
    }
    if (result != AVERROR(EAGAIN))
    {
      return captureError("receive frame", result);
    }

    // Some devices return EAGAIN between frames instead of blocking.
    result = av_read_frame(m_input, m_packet);
    if (m_stop_requested.load())
    {
      return false;
    }
    if (result == AVERROR(EAGAIN))
    {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
      continue;
    }
    if (result == AVERROR_EOF)
    {
      // Flush delayed output from a finite source.
      result = avcodec_send_packet(m_decoder, nullptr);
    }
    else if (result < 0)
    {
      return captureError("read screen", result);
    }
    else
    {
      // Ignore other streams and release the packet on every path.
      if (m_packet->stream_index == m_video_stream)
      {
        result = avcodec_send_packet(m_decoder, m_packet);
      }
      av_packet_unref(m_packet);
    }
    if (result < 0)
    {
      return captureError("submit video packet", result);
    }
  }
  return false;
}

}  // namespace open_screen_share
