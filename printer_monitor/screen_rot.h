// screen_rot - the landscape screen (320 x 240) on the panel's native portrait memory (240 x 320). Pure C++ (host-tested).
//
// The rotation is done in software on purpose: the SAME two formulas turn the picture (ui_driver flush) and the touch points
// (ui_driver touch), so the image and the touch can never disagree, and the mapping is checked by the host tests.
//
// PM_SCREEN_FLIP 0: the panel's native BOTTOM edge (row 319, the side with the wider bezel) is on the RIGHT of the landscape
//                   screen - the device is turned 90 degrees anticlockwise from its old portrait position.
// PM_SCREEN_FLIP 1: the same turned by 180 degrees (wider bezel on the LEFT). Change it in monitor_config.h if needed.
#pragma once
#include <stdint.h>

namespace pm {

constexpr int SCR_W = 320, SCR_H = 240;          // what the UI draws (landscape)
constexpr int NAT_W = 240, NAT_H = 320;          // the panel's memory (portrait)

// screen (X, Y) -> native (x, y)
inline void scrToNat(int X, int Y, int &x, int &y, bool flip) {
  if (!flip) { x = NAT_W - 1 - Y; y = X; }
  else       { x = Y; y = NAT_H - 1 - X; }
}
// native (x, y) -> screen (X, Y)  (the exact inverse of scrToNat)
inline void natToScr(int x, int y, int &X, int &Y, bool flip) {
  if (!flip) { X = y; Y = NAT_W - 1 - x; }
  else       { X = NAT_H - 1 - y; Y = x; }
}

// The native window covered by the screen rectangle [X1..X2] x [Y1..Y2] (inclusive corners).
inline void natWindow(int X1, int Y1, int X2, int Y2, bool flip, int &x1, int &y1, int &x2, int &y2) {
  int ax, ay, bx, by;
  scrToNat(X1, Y1, ax, ay, flip);
  scrToNat(X2, Y2, bx, by, flip);
  x1 = ax < bx ? ax : bx; x2 = ax < bx ? bx : ax;
  y1 = ay < by ? ay : by; y2 = ay < by ? by : ay;
}

// Rotates a w x h block of screen pixels (row-major) into the native window's row-major order (h columns x w rows).
// T is the pixel type (16-bit on the board).
template <typename T>
inline void rotateToNative(const T *src, int w, int h, T *dst, bool flip) {
  // native row j, column i: flip 0 -> screen column j, screen row (h-1-i); flip 1 -> screen column (w-1-j), screen row i
  if (!flip) {
    for (int j = 0; j < w; j++) { T *d = dst + (long)j * h; for (int i = 0; i < h; i++) d[i] = src[(long)(h - 1 - i) * w + j]; }
  } else {
    for (int j = 0; j < w; j++) { T *d = dst + (long)j * h; const int c = w - 1 - j; for (int i = 0; i < h; i++) d[i] = src[(long)i * w + c]; }
  }
}

}  // namespace pm
