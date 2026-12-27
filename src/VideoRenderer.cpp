#include "VideoRenderer.h"

#include <glad/glad.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>

extern "C"
{
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}

namespace open_screen_share
{
namespace
{

// Four corners form two triangles in a strip. FFmpeg starts at the top row,
// so the top vertices sample the first row uploaded to the texture.
constexpr char c_vertex_shader[] = R"(#version 330 core
out vec2 uv;
const vec2 corners[4] = vec2[4](vec2(-1, -1), vec2(1, -1),
                                vec2(-1,  1), vec2(1,  1));
void main()
{
  vec2 p = corners[gl_VertexID];
  gl_Position = vec4(p, 0, 1);
  uv = vec2(p.x, -p.y) * 0.5 + 0.5;
}
)";

// Video is opaque even when the source has an unused fourth byte (BGR0).
constexpr char c_fragment_shader[] = R"(#version 330 core
uniform sampler2D video;
in vec2 uv;
out vec4 color;
void main()
{
  color = vec4(texture(video, uv).rgb, 1.0);
}
)";

// Attached shaders stay alive until their program is deleted.
bool attachShader(GLuint program, GLenum type, const char* source)
{
  const GLuint shader = glCreateShader(type);
  if (!shader)
  {
    std::fprintf(stderr, "VideoRenderer: cannot create shader\n");
    return false;
  }
  glShaderSource(shader, 1, &source, nullptr);
  glCompileShader(shader);
  GLint compiled = GL_FALSE;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
  if (!compiled)
  {
    char log[1024] = {};
    glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
    std::fprintf(stderr, "VideoRenderer: shader compilation: %s\n", log);
    glDeleteShader(shader);
    return false;
  }
  glAttachShader(program, shader);
  glDeleteShader(shader);
  return true;
}

// Reject missing planes, hardware surfaces and truncated rows before passing
// pointers to the driver or scaler. FFmpeg permits negative line strides.
bool validFrame(const AVFrame& frame)
{
  if (frame.format < 0 || frame.format >= AV_PIX_FMT_NB)
  {
    return false;
  }
  const auto format = static_cast<AVPixelFormat>(frame.format);
  const AVPixFmtDescriptor* descriptor = av_pix_fmt_desc_get(format);
  int minimum[4];
  if (!descriptor || (descriptor->flags & AV_PIX_FMT_FLAG_HWACCEL) ||
      frame.width <= 0 || frame.height <= 0 ||
      av_image_check_size(frame.width, frame.height, 0, nullptr) < 0 ||
      av_image_fill_linesizes(minimum, format, frame.width) < 0)
  {
    return false;
  }
  for (int i = 0; i < 4; ++i)
  {
    const auto stride = std::abs(static_cast<std::int64_t>(frame.linesize[i]));
    if (minimum[i] && (!frame.data[i] || stride < minimum[i]))
    {
      return false;
    }
  }
  return !(descriptor->flags & AV_PIX_FMT_FLAG_PAL) || frame.data[1];
}

}  // namespace

VideoRenderer::VideoRenderer(QueueOutput<FramePtr>& queue) : m_queue(&queue)
{
}

VideoRenderer::~VideoRenderer()
{
  dispose();
}

bool VideoRenderer::initialize()
{
  // Do not replace live GL objects or reuse a disposed queue.
  if (!m_queue || m_program)
  {
    std::fprintf(stderr, "VideoRenderer: already initialized or disposed\n");
    return false;
  }

  // The caller supplies the current context; the renderer never creates one.
  if (!GLAD_GL_VERSION_3_3 && (!gladLoadGL() || !GLAD_GL_VERSION_3_3))
  {
    std::fprintf(stderr, "VideoRenderer: OpenGL 3.3 is required\n");
    return false;
  }

  // The sampler defaults to texture unit zero. The vertex shader generates
  // positions from gl_VertexID, so no vertex buffer needs to be uploaded.
  m_program = glCreateProgram();
  if (!m_program ||
      !attachShader(m_program, GL_VERTEX_SHADER, c_vertex_shader) ||
      !attachShader(m_program, GL_FRAGMENT_SHADER, c_fragment_shader))
  {
    dispose();
    return false;
  }
  glLinkProgram(m_program);
  GLint linked = GL_FALSE;
  glGetProgramiv(m_program, GL_LINK_STATUS, &linked);
  if (!linked)
  {
    char log[1024] = {};
    glGetProgramInfoLog(m_program, sizeof(log), nullptr, log);
    std::fprintf(stderr, "VideoRenderer: shader linking: %s\n", log);
    dispose();
    return false;
  }
  glGenVertexArrays(1, &m_vertex_array);
  glGenTextures(1, &m_texture);
  if (!m_vertex_array || !m_texture)
  {
    std::fprintf(stderr, "VideoRenderer: cannot create GL objects\n");
    dispose();
    return false;
  }
  return true;
}

bool VideoRenderer::loadFrame(const AVFrame& frame)
{
  // Direct uploads cover common RGB and desktop capture formats.
  GLenum format = GL_RGBA;
  int pixel_size = 4;
  switch (frame.format)
  {
    case AV_PIX_FMT_RGBA:
    case AV_PIX_FMT_RGB0:
      break;
    case AV_PIX_FMT_BGRA:
    case AV_PIX_FMT_BGR0:
      format = GL_BGRA;
      break;
    case AV_PIX_FMT_RGB24:
    case AV_PIX_FMT_BGR24:
      format = frame.format == AV_PIX_FMT_RGB24 ? GL_RGB : GL_BGR;
      pixel_size = 3;
      break;
    default:
      format = 0;
  }

  // Reuse a conversion buffer for planar YUV, negative strides and padding
  // that cannot be expressed as a whole number of OpenGL pixels.
  const AVFrame* pixels = &frame;
  if (!format || frame.linesize[0] < 0 || frame.linesize[0] % pixel_size)
  {
    if (!m_scaler)
    {
      m_scaler = sws_alloc_context();
    }
    if (!m_rgba)
    {
      m_rgba.reset(av_frame_alloc());
    }
    if (!m_scaler || !m_rgba)
    {
      std::fprintf(stderr, "VideoRenderer: cannot allocate converter\n");
      return false;
    }
    if (m_rgba->width != frame.width || m_rgba->height != frame.height)
    {
      av_frame_unref(m_rgba.get());
      m_rgba->width = frame.width;
      m_rgba->height = frame.height;
      m_rgba->format = AV_PIX_FMT_RGBA;
    }
    // For RGBA only the layout changes. av_frame_copy handles negative
    // strides without sending them through swscale's same-format fast path.
    if (!m_rgba->data[0] && av_frame_get_buffer(m_rgba.get(), 32) < 0)
    {
      std::fprintf(stderr, "VideoRenderer: cannot allocate pixel buffer\n");
      return false;
    }
    const int result = frame.format == AV_PIX_FMT_RGBA
                           ? av_frame_copy(m_rgba.get(), &frame)
                           : sws_scale_frame(m_scaler, m_rgba.get(), &frame);
    if (result < 0)
    {
      std::fprintf(stderr, "VideoRenderer: cannot convert format %d\n",
                   frame.format);
      return false;
    }
    pixels = m_rgba.get();
    pixel_size = 4;
    format = GL_RGBA;
  }

  // The frame holds CPU pointers, not offsets into a caller's unpack buffer.
  GLint buffer, alignment, row_length, skip_rows, skip_pixels;
  glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &buffer);
  glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
  glGetIntegerv(GL_UNPACK_ROW_LENGTH, &row_length);
  glGetIntegerv(GL_UNPACK_SKIP_ROWS, &skip_rows);
  glGetIntegerv(GL_UNPACK_SKIP_PIXELS, &skip_pixels);
  glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
  glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
  glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, pixels->linesize[0] / pixel_size);
  if (m_width != frame.width || m_height != frame.height)
  {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, frame.width, frame.height, 0,
                 format, GL_UNSIGNED_BYTE, pixels->data[0]);
  }
  else
  {
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, m_width, m_height, format,
                    GL_UNSIGNED_BYTE, pixels->data[0]);
  }
  // Restore the caller's pixel transfer state even if the upload failed.
  glBindBuffer(GL_PIXEL_UNPACK_BUFFER, buffer);
  glPixelStorei(GL_UNPACK_SKIP_ROWS, skip_rows);
  glPixelStorei(GL_UNPACK_SKIP_PIXELS, skip_pixels);
  glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, row_length);
  if (glGetError() != GL_NO_ERROR)
  {
    std::fprintf(stderr, "VideoRenderer: texture upload failed\n");
    return false;
  }
  m_width = frame.width;
  m_height = frame.height;
  return true;
}

bool VideoRenderer::update()
{
  // Only consume frames while the renderer is ready to draw them.
  if (!m_program)
  {
    return false;
  }
  auto frame = m_queue->tryPop();
  if (!frame)
  {
    return false;
  }
  if (!*frame || !validFrame(**frame))
  {
    std::fprintf(stderr, "VideoRenderer: invalid video frame\n");
    return false;
  }

  // Upload to unit zero, releasing the queue's frame before drawing.
  GLint active, texture;
  glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
  glActiveTexture(GL_TEXTURE0);
  glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
  glBindTexture(GL_TEXTURE_2D, m_texture);
  const bool uploaded = loadFrame(**frame);
  frame.reset();
  if (uploaded)
  {
    // Draw into the caller's framebuffer and viewport without presenting it.
    GLint program, vertex_array, sampler;
    glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vertex_array);
    glGetIntegerv(GL_SAMPLER_BINDING, &sampler);
    glBindSampler(0, 0);
    glUseProgram(m_program);
    glBindVertexArray(m_vertex_array);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(vertex_array);
    glUseProgram(program);
    glBindSampler(0, sampler);
  }
  glBindTexture(GL_TEXTURE_2D, texture);
  glActiveTexture(active);
  if (glGetError() != GL_NO_ERROR)
  {
    std::fprintf(stderr, "VideoRenderer: draw failed\n");
    return false;
  }
  return uploaded;
}

void VideoRenderer::dispose()
{
  // The owner keeps the context current until these handles are released.
  m_queue = nullptr;
  if (m_texture)
  {
    glDeleteTextures(1, &m_texture);
    m_texture = 0;
  }
  if (m_vertex_array)
  {
    glDeleteVertexArrays(1, &m_vertex_array);
    m_vertex_array = 0;
  }
  if (m_program)
  {
    glDeleteProgram(m_program);
    m_program = 0;
  }
  m_rgba.reset();
  sws_free_context(&m_scaler);
}

}  // namespace open_screen_share
