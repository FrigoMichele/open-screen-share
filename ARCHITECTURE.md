# Software architecture

Implement each component as a modular, independently testable class.

- **Screen capture:** Capture frames with libav and push them to the raw-frame queue. Implement a disposable interface.
- **Screen compression:** Pop raw frames, encode them, and push the resulting packets to the encoded-packet queue. Make the codec a template parameter and implement a disposable interface.
- **Client and server:** Use separate classes for one-way communication. Make the transport protocol a template parameter, starting with QUIC.
- **Stream decoding:** Decode the video stream with FFmpeg.
- **Video rendering:** Render the video on screen with OpenGL.

## Queue requirements

- **Structure:** `BoundedQueue<T>` is a fixed-capacity, mutex-protected SPSC ring buffer.
- **Producer:** Pass `QueueInput<T>&` for `push(T item)`.
- **Consumer:** Pass `QueueOutput<T>&` for `tryPop()`. Return the oldest item or `std::nullopt` if empty.
- **Element type:** Support move-only types. Keep `BoundedQueue<T>` independent of how payloads are allocated and released.
- **Ownership:**  template argument define ownership, not the queue itself. Use as template `std::unique_ptr` with FFmpeg deleters as queue elements. Move ownership of `AVFrame` and `AVPacket` without copying media data. Or pass without `std::unique_ptr` to copy the strucuture. (this solution is the  more flexible);
- **Lifetime:** The queue must live while any QueueInput or QueueOutput exist;
- **Overflow:** Drop the oldest raw frame;
