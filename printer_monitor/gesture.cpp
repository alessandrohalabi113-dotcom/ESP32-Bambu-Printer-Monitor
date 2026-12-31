#include "gesture.h"
#include <stdlib.h>

namespace pm {

GestureResult GestureDetector::feed(bool down, int16_t x, int16_t y, uint32_t now) {
  GestureResult r;
  if (down) {
    if (!down_) {                                          // new press
      down_ = true; moved_ = false;
      sx_ = lx_ = x; sy_ = ly_ = y; t0_ = now;
      r.pressEdge = true; r.x = x; r.y = y;
      return r;
    }
    lx_ = x; ly_ = y;
    if (abs(lx_ - sx_) > PM_TAP_SLOP_PX || abs(ly_ - sy_) > PM_TAP_SLOP_PX) moved_ = true;
    return r;
  }
  if (!down_) return r;                                    // still up
  // release
  down_ = false;
  r.released = true; r.x = lx_; r.y = ly_;
  const bool swallowed = swallow_;
  swallow_ = false;
  if (swallowed) { moved_ = false; return r; }
  const int dx = lx_ - sx_, dy = ly_ - sy_;
  const uint32_t dt = (uint32_t)(now - t0_);
  if (!moved_) {
    r.kind = GestureKind::Tap;
  } else if (swipeEnabled_ && abs(dx) >= PM_SWIPE_MIN_PX && abs(dx) * 10 >= abs(dy) * 16 && dt <= (uint32_t)PM_SWIPE_MAX_MS) {
    r.kind = dx < 0 ? GestureKind::SwipeLeft : GestureKind::SwipeRight;
  }                                                         // otherwise: a drag / scroll / sloppy swipe -> no action
  moved_ = false;
  return r;
}

}  // namespace pm
