# Software architecture

Implement each component as a modular, independently testable class.

- **Screen capture:** Capture frames with libav and push them to the raw-frame queue. Implement a disposable interface.
- **Screen compression:** Pop raw frames, encode them, and push the resulting packets to the encoded-packet queue. Make the codec a template parameter and implement a disposable interface.
- **Client and server:** Use separate classes for one-way communication. Make the transport protocol a template parameter, starting with QUIC.
- **Stream decoding:** Decode the video stream with FFmpeg.
- **Video rendering:** Pop decoded frames from the decoded-frame queue and render them on screen with OpenGL. Implement a disposable interface.

## Queue requirements

- **Structure:** `BoundedQueue<T>` is a fixed-capacity, thread-safe SPSC ring buffer.
- **Threading:** The queue owner may pass `QueueInput<T>&` to a producer thread and `QueueOutput<T>&` to a separate consumer thread while retaining ownership on a third thread. Synchronize `push()` and `tryPop()` internally, including when `push()` drops the oldest item.
- **Producer:** Pass `QueueInput<T>&` for `push(T item)`.
- **Consumer:** Pass `QueueOutput<T>&` for `tryPop()`. Return the oldest item or `std::nullopt` if empty.
- **Element type:** Support move-only types. Keep `BoundedQueue<T>` independent of how payloads are allocated and released.
- **Ownership:**  template argument define ownership, not the queue itself. Use as template `std::unique_ptr` with FFmpeg deleters as queue elements. Move ownership of `AVFrame` and `AVPacket` without copying media data. Or pass without `std::unique_ptr` to copy the strucuture. (this solution is the  more flexible);
- **Lifetime:** The owner must ensure both threads have finished using their interfaces before destroying them. The queue must outlive both interfaces.
- **Overflow:** Drop the oldest raw frame;

## Screen capture requirements

- **Structure:** `ScreenCapture` implements the disposable interface and is the sole producer for the raw-frame queue.
- **Output:** Pass `QueueInput<FramePtr>* const` to the constructor. The pointer is fixed, but the queue remains writable. The caller owns the queue and must keep it alive until `dispose()` returns.
- **Input:** Pass the YAML `screen_id` string unchanged to `initialize(screen_id)`. This opens the platform’s `libavdevice` capture backend and starts capture, returning `false` on startup failure.
- **Threading:** `ScreenCapture` owns a dedicated capture thread that calls `update()` in a loop.
- **Update:** Each successful `update()` captures one uncompressed `AVFrame`, preserves its timestamp, and pushes it to the raw-frame queue. Leave encoding to screen compression.
- **Ownership:** Define `FramePtr` as a `std::unique_ptr` to `AVFrame` with a deleter that calls `av_frame_free()`. Call `push(std::move(frame))` for each frame without copying pixel data. Let the queue handle overflow.

## Video rendering requirements

- **Structure:** `VideoRenderer` implements the disposable interface and is the sole consumer of the decoded-frame queue.
- **Input:** Pass `QueueOutput<FramePtr>&` to the constructor. The caller owns the queue and must keep it alive until `dispose()` returns.
- **Initialization:** Call `bool initialize()` on the rendering thread with the OpenGL context current. No frames are consumed until initialization succeeds.
- **Update:** `bool update()` calls `tryPop()` once. Return `false` without rendering if the queue is empty. Otherwise, render the oldest decoded `AVFrame` and return `true`.
- **Ownership:** Take ownership of the popped `FramePtr` and release it after uploading the frame to OpenGL.
- **Update:** Read the frame’s `width`, `height`, and `format`. Upload pixel data to OpenGL as texture, print tecture over two triangular mesh (rectangular shape).
- **Threading:** The caller owns the window and OpenGL context. Keep window events on the main thread. On a dedicated render thread, make the context current, create and initialize the renderer, and present only when `update()` returns `true`. Destroy the renderer before detaching the context and join the thread before destroying the window.