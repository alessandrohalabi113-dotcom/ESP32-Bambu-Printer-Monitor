// gesture - turns raw touch samples into at most ONE action per press: Tap, SwipeLeft or SwipeRight.
// Pure C++ (host-tested). The UI hit-tests taps itself and uses moving() to keep presses that turned into
// drags/swipes from also counting as taps, so a swipe can never press a button and a tap can never navigate.
#pragma once
#include <stdint.h>
#include "pm_tunables.h"

namespace pm {

enum class GestureKind : uint8_t { None = 0, Tap, SwipeLeft, SwipeRight };

struct GestureResult {
  GestureKind kind = GestureKind::None;
  int16_t x = 0, y = 0;                          // tap position / swipe end position
  bool pressEdge = false;                        // this sample started a new press (x,y = where)
  bool released = false;                         // this sample ended a press
};

class GestureDetector {
 public:
  void setSwipeEnabled(bool on) { swipeEnabled_ = on; }
  // Discard the gesture of the press in progress (e.g. the touch that only woke a dimmed screen).
  void swallowCurrent() { swallow_ = true; }
  // Feed every touch sample. down==false when no finger is on the glass.
  GestureResult feed(bool down, int16_t x, int16_t y, uint32_t nowMs);

  bool pressed() const { return down_; }
  bool moved() const { return moved_; }          // the press travelled further than a tap may
  int16_t startX() const { return sx_; }
  int16_t startY() const { return sy_; }

 private:
  bool down_ = false, moved_ = false, swallow_ = false, swipeEnabled_ = true;
  int16_t sx_ = 0, sy_ = 0, lx_ = 0, ly_ = 0;
  uint32_t t0_ = 0;
};

}  // namespace pm
