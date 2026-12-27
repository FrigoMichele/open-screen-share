#ifndef OPEN_SCREEN_SHARE_INCLUDE_FRAME_PTR_H_
#define OPEN_SCREEN_SHARE_INCLUDE_FRAME_PTR_H_

#include <memory>

extern "C"
{
#include <libavutil/frame.h>
}

namespace open_screen_share
{

// Release the frame and its references to FFmpeg's pixel buffers together.
struct FrameDeleter
{
  // Adapt FFmpeg's pointer-to-pointer API to std::unique_ptr.
  void operator()(AVFrame* frame) const noexcept
  {
    av_frame_free(&frame);
  }
};

using FramePtr = std::unique_ptr<AVFrame, FrameDeleter>;

}  // namespace open_screen_share

#endif  // OPEN_SCREEN_SHARE_INCLUDE_FRAME_PTR_H_
