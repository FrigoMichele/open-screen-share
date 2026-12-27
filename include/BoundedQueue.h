#ifndef OPEN_SCREEN_SHARE_INCLUDE_BOUNDED_QUEUE_H_
#define OPEN_SCREEN_SHARE_INCLUDE_BOUNDED_QUEUE_H_

#include <cstddef>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "QueueInput.h"
#include "QueueOutput.h"

namespace open_screen_share
{

// Fixed-capacity ring for one producer and one consumer. The owner must join
// both threads before destroying the queue and its two interfaces.
template <typename T>
class BoundedQueue final : public QueueInput<T>, public QueueOutput<T>
{
 public:
  // Allocates all slots up front. Capacity must be positive.
  explicit BoundedQueue(std::size_t capacity) : m_slots(capacity)
  {
    if (capacity == 0)
    {
      throw std::invalid_argument("BoundedQueue capacity must be positive");
    }
  }

  // Appends an item, dropping the oldest item if the ring is full.
  void push(T item) override
  {
    // Release an evicted payload (e.g. a frame) after unlocking the queue.
    std::optional<T> dropped;
    std::lock_guard<std::mutex> lock(m_mutex);
    auto& slot = m_slots[m_write];
    if (slot)
    {
      // An occupied write slot means the read and write indices coincide.
      dropped.emplace(std::move(*slot));
      m_read = nextIndex(m_read);
    }
    slot.emplace(std::move(item));
    m_write = nextIndex(m_write);
  }

  // Moves out the oldest item without waiting for new input.
  std::optional<T> tryPop() override
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto& slot = m_slots[m_read];
    if (!slot)
    {
      return std::nullopt;
    }
    auto item = std::move(slot);
    slot.reset();
    m_read = nextIndex(m_read);
    return item;
  }

 private:
  // Wraps the index back to the first slot at the end of the ring.
  std::size_t nextIndex(std::size_t index) const
  {
    return index + 1 == m_slots.size() ? 0 : index + 1;
  }

  std::mutex m_mutex;
  std::vector<std::optional<T>> m_slots;
  std::size_t m_read = 0;
  std::size_t m_write = 0;
};

}  // namespace open_screen_share

#endif  // OPEN_SCREEN_SHARE_INCLUDE_BOUNDED_QUEUE_H_
