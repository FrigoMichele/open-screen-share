#include <gtest/gtest.h>

#include <atomic>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>

#include "BoundedQueue.h"
#include "QueueInput.h"
#include "QueueOutput.h"

namespace open_screen_share
{
namespace
{

// A ring needs at least one slot to accept an item.
TEST(BoundedQueueTest, RejectsZeroCapacity)
{
  EXPECT_THROW(BoundedQueue<int>(0), std::invalid_argument);
}

// Verify FIFO order after the write index wraps and the queue overflows.
TEST(BoundedQueueTest, DropsOnlyTheOldestItemAcrossWraparound)
{
  BoundedQueue<int> queue(3);
  EXPECT_FALSE(queue.tryPop());

  // Free the first slot and reuse it before overflowing the ring.
  queue.push(1);
  queue.push(2);
  EXPECT_EQ(queue.tryPop(), 1);
  queue.push(3);
  queue.push(4);
  queue.push(5);

  // Only 2 should have been dropped.
  EXPECT_EQ(queue.tryPop(), 3);
  EXPECT_EQ(queue.tryPop(), 4);
  EXPECT_EQ(queue.tryPop(), 5);
  EXPECT_FALSE(queue.tryPop());
}

// Check ownership on eviction, successful pop and queue destruction.
TEST(BoundedQueueTest, TransfersMoveOnlyItemsAndReleasesEachExactlyOnce)
{
  // Simulate a frame with a custom deleter and no move assignment.
  int releases = 0;
  auto release = [&releases](int* frame)
  {
    ++releases;
    delete frame;
  };
  using Frame = std::unique_ptr<int, decltype(release)>;

  // Overwriting the only slot must release the first frame immediately.
  {
    BoundedQueue<Frame> queue(1);
    queue.push(Frame(new int(1), release));
    queue.push(Frame(new int(2), release));
    EXPECT_EQ(releases, 1);

    // Ownership of the second frame passes to the consumer.
    auto frame = queue.tryPop();
    ASSERT_TRUE(frame && *frame);
    EXPECT_EQ(**frame, 2);
    EXPECT_EQ(releases, 1);
    frame.reset();
    EXPECT_EQ(releases, 2);

    // The queue must release any remaining frame on destruction.
    queue.push(Frame(new int(3), release));
  }
  EXPECT_EQ(releases, 3);
}

// A slower consumer may skip frames but must receive them in capture order.
TEST(BoundedQueueTest, ConcurrentProducerAndConsumerPreserveOrder)
{
  constexpr int c_frame_count = 10000;
  BoundedQueue<int> queue(8);
  QueueInput<int>& input = queue;
  QueueOutput<int>& output = queue;
  std::atomic<bool> finished{false};
  std::vector<int> received;

  // Check completion before draining so the final frame cannot be missed.
  std::thread consumer(
      [&]
      {
        bool done = false;
        while (!done)
        {
          done = finished.load();
          while (auto frame = output.tryPop())
          {
            received.push_back(*frame);
          }
        }
      });

  // Simulate a capture thread that can outpace the consumer.
  std::thread producer(
      [&]
      {
        for (int id = 1; id <= c_frame_count; ++id)
        {
          input.push(id);
        }
        finished.store(true);
      });
  producer.join();
  consumer.join();

  // Gaps are allowed, but duplicates, reordering and losing the last are not.
  ASSERT_FALSE(received.empty());
  EXPECT_EQ(received.back(), c_frame_count);
  for (std::size_t i = 1; i < received.size(); ++i)
  {
    EXPECT_LT(received[i - 1], received[i]);
  }
  EXPECT_FALSE(output.tryPop());
}

}  // namespace
}  // namespace open_screen_share
