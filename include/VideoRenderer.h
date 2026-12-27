#ifndef OPEN_SCREEN_SHARE_INCLUDE_VIDEO_RENDERER_H_
#define OPEN_SCREEN_SHARE_INCLUDE_VIDEO_RENDERER_H_

#include "Disposable.h"
#include "FramePtr.h"
#include "QueueOutput.h"

struct SwsContext;

namespace open_screen_share
{

// Draws decoded frames into the caller's current OpenGL 3.3 viewport. Create,
// use and destroy this object on the thread that owns the current context.
class VideoRenderer final : public Disposable
{
 public:
  // The caller owns the queue and keeps it alive until dispose() returns.
  explicit VideoRenderer(QueueOutput<FramePtr>& queue);

  // Release resources before the caller destroys the context.
  ~VideoRenderer() override;

  // Create GL resources with the caller's context current on the render thread.
  bool initialize();

  // After initialization, poll once. Present only if a frame was drawn.
  bool update();

  // Release the GL objects and conversion buffers. Repeated calls are safe.
  void dispose() override;

 private:
  // Upload packed pixels directly or convert other software formats to RGBA.
  bool loadFrame(const AVFrame& frame);

  QueueOutput<FramePtr>* m_queue;
  unsigned int m_program = 0;
  unsigned int m_vertex_array = 0;
  unsigned int m_texture = 0;
  int m_width = 0;
  int m_height = 0;
  SwsContext* m_scaler = nullptr;
  FramePtr m_rgba;
};

}  // namespace open_screen_share

#endif  // OPEN_SCREEN_SHARE_INCLUDE_VIDEO_RENDERER_H_
