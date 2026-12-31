// board_hal - display (ST7789 via esp_lcd), backlight. Ported from the Study Tracker's hal_board (proven on this board).
#pragma once
#include <Arduino.h>

// Brings up the backlight pin (off) and the LCD. Returns false if the LCD driver failed.
bool boardInit();

// Called from the SPI driver (interrupt context) when a draw_bitmap transfer has finished.
typedef void (*LcdDoneCb)(void);
void lcdSetFlushDoneCallback(LcdDoneCb cb);

// Queues a draw. x2/y2 are INCLUSIVE (LVGL convention). `px` must stay valid until the done callback.
void lcdDraw(int x1, int y1, int x2, int y2, const void *px);

void    lcdSetBacklight(uint8_t percent);     // 5..100
uint8_t lcdBacklight();

// Blocking: paints coloured bands (top to bottom: red, green, blue, white, black) - verifies colour order,
// inversion and orientation. Used at boot (short) and from the serial console ('c').
void lcdTestPattern(uint32_t holdMs);
