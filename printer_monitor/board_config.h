// =============================================================================
//  Printer Monitor - hardware map
//  Target: Waveshare ESP32-S3-Touch-LCD-2.8 (SKU 27690), hardware revision V2
//          (ST7789 display + CST3530 capacitive touch controller).
//
//  EVERYTHING in this file comes from the earlier "Study Tracker" project, where it was confirmed on the
//  owner's board on 2026-10-14 (see that project's CLAUDE.md section 8a): LCD up, CST3530 found at 0x58,
//  GPIO2 = touch reset, 100 kHz touch bus, touch input working. Pin numbers originate from Waveshare's
//  schematic (https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-2.8/ESP32-S3-Touch-LCD-2.8.pdf).
//  NOT confirmed there: LCD colour inversion / orientation flags (use the colour test: see README).
// =============================================================================
#pragma once

#define FW_NAME     "Printer Monitor"
#define FW_VERSION  "0.3.0"
#define FW_BOARD    "Waveshare ESP32-S3-Touch-LCD-2.8 V2 (CST3530)"

// ---------------------------------------------------------------- display ----
// The panel's NATIVE size (portrait memory). The UI is landscape 320 x 240; ui_driver rotates in software (screen_rot.h).
#define LCD_W            240
#define LCD_H            320
#define PIN_LCD_MOSI     45
#define PIN_LCD_SCLK     40
#define PIN_LCD_CS       42
#define PIN_LCD_DC       41
#define PIN_LCD_RST      39
#define PIN_LCD_BL        5       // backlight, driven through a transistor: HIGH = on
#define LCD_SPI_HZ       40000000
#define LCD_BUF_LINES    32       // LVGL draw buffer height (two buffers)

// If colours look wrong on the first run, change these (README, "First run"):
#define LCD_INVERT_COLORS 1       // IPS ST7789 panels normally need inversion ON
#define LCD_BGR_ORDER     0       // 1 if red and blue are swapped
#define LCD_MIRROR_X      0       // 1 if the picture is mirrored left-right
#define LCD_MIRROR_Y      0       // 1 if the picture is mirrored top-bottom
#define LCD_SWAP_XY       0       // leave 0: the panel stays in its native portrait mode; landscape is done in software

// ------------------------------------------------------------------ touch ----
#define PIN_TP_SDA        1       // dedicated touch I2C bus (Wire1)
#define PIN_TP_SCL        3
#define PIN_TP_INT        4
#define PIN_TP_RST        2
#define TOUCH_I2C_HZ      100000  // Waveshare's esp_lcd_touch_cst3530 driver uses 100 kHz
#define TOUCH_ADDR_A      0x58    // CST3530 address used by Waveshare for this chip (confirmed on the board)
#define TOUCH_ADDR_B      0x1A    // SensorLib default; tried if 0x58 does not answer

#define PIN_BOOT_BTN      0       // on-board BOOT button: held during power-up = touch calibration screen

#define SERIAL_BAUD       115200
