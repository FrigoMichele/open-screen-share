#ifndef OPEN_SCREEN_SHARE_INCLUDE_QUEUE_OUTPUT_H_
#define OPEN_SCREEN_SHARE_INCLUDE_QUEUE_OUTPUT_H_

#include <optional>

namespace open_screen_share
{

// Consumer interface. Pass by reference to the thread receiving items.
template <typename T>
class QueueOutput
{
 public:
  // The owner destroys the queue after the consumer stops using this interface.
  virtual ~QueueOutput() = default;

  // Returns the oldest item, or std::nullopt if the queue is empty.
  virtual std::optional<T> tryPop() = 0;
};

}  // namespace open_screen_share

#endif  // OPEN_SCREEN_SHARE_INCLUDE_QUEUE_OUTPUT_H_
