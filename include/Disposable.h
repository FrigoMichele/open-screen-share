#ifndef OPEN_SCREEN_SHARE_INCLUDE_DISPOSABLE_H_
#define OPEN_SCREEN_SHARE_INCLUDE_DISPOSABLE_H_

namespace open_screen_share
{

// Common shutdown interface for components that own resources.
class Disposable
{
 public:
  // Allow destruction through the interface.
  virtual ~Disposable() = default;

  // Stop the component and release its resources. Repeated calls are safe.
  virtual void dispose() = 0;
};

}  // namespace open_screen_share

#endif  // OPEN_SCREEN_SHARE_INCLUDE_DISPOSABLE_H_
