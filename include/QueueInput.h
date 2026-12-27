#ifndef OPEN_SCREEN_SHARE_INCLUDE_QUEUE_INPUT_H_
#define OPEN_SCREEN_SHARE_INCLUDE_QUEUE_INPUT_H_

namespace open_screen_share
{

// Producer interface. Pass by reference to the thread supplying items.
template <typename T>
class QueueInput
{
 public:
  // The owner destroys the queue after the producer stops using this interface.
  virtual ~QueueInput() = default;

  // Takes ownership of the supplied value.
  virtual void push(T item) = 0;
};

}  // namespace open_screen_share

#endif  // OPEN_SCREEN_SHARE_INCLUDE_QUEUE_INPUT_H_
