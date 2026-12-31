#include "board_hal.h"
#include "board_config.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lcd_panel_ops.h"
#include "esp_heap_caps.h"

static esp_lcd_panel_io_handle_t s_io = nullptr;
static esp_lcd_panel_handle_t    s_panel = nullptr;
static LcdDoneCb                 s_doneCb = nullptr;
static volatile bool             s_testBusy = false;
static bool                      s_testMode = false;
static uint8_t                   s_bl = 80;
static bool                      s_blAttached = false;

void lcdSetFlushDoneCallback(LcdDoneCb cb) { s_doneCb = cb; }

static bool onColorDone(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *, void *) {
  if (s_testMode) s_testBusy = false;
  else if (s_doneCb) s_doneCb();
  return false;
}

void lcdSetBacklight(uint8_t pct) {
  if (pct < 5) pct = 5;
  if (pct > 100) pct = 100;
  s_bl = pct;
  if (!s_blAttached) {
    s_blAttached = ledcAttach(PIN_LCD_BL, 5000, 8);
    if (!s_blAttached) { pinMode(PIN_LCD_BL, OUTPUT); digitalWrite(PIN_LCD_BL, HIGH); return; }
  }
  ledcWrite(PIN_LCD_BL, (uint32_t)(255UL * pct / 100UL));
}
uint8_t lcdBacklight() { return s_bl; }

void lcdDraw(int x1, int y1, int x2, int y2, const void *px) {
  if (!s_panel) { if (s_doneCb) s_doneCb(); return; }
  esp_err_t e = esp_lcd_panel_draw_bitmap(s_panel, x1, y1, x2 + 1, y2 + 1, px);
  if (e != ESP_OK) {
    Serial.printf("[LCD] draw_bitmap failed: %s\n", esp_err_to_name(e));
    if (s_doneCb) s_doneCb();                        // never leave LVGL waiting
  }
}

bool boardInit() {
  Serial.printf("[BOARD] %s  fw %s\n", FW_BOARD, FW_VERSION);
  pinMode(PIN_LCD_BL, OUTPUT);
  digitalWrite(PIN_LCD_BL, LOW);                      // dark until the first frame is drawn

  spi_bus_config_t bus = {};
  bus.mosi_io_num = PIN_LCD_MOSI;
  bus.miso_io_num = -1;
  bus.sclk_io_num = PIN_LCD_SCLK;
  bus.quadwp_io_num = -1;
  bus.quadhd_io_num = -1;
  bus.max_transfer_sz = LCD_W * LCD_BUF_LINES * 2 + 64;
  esp_err_t e = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
  if (e != ESP_OK) { Serial.printf("[LCD] spi_bus_initialize failed: %s\n", esp_err_to_name(e)); return false; }

  esp_lcd_panel_io_spi_config_t io = {};
  io.dc_gpio_num = PIN_LCD_DC;
  io.cs_gpio_num = PIN_LCD_CS;
  io.pclk_hz = LCD_SPI_HZ;
  io.lcd_cmd_bits = 8;
  io.lcd_param_bits = 8;
  io.spi_mode = 0;
  io.trans_queue_depth = 10;
  io.on_color_trans_done = onColorDone;
  e = esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io, &s_io);
  if (e != ESP_OK) { Serial.printf("[LCD] panel_io_spi failed: %s\n", esp_err_to_name(e)); return false; }

  esp_lcd_panel_dev_config_t pc = {};
  pc.reset_gpio_num = PIN_LCD_RST;
  pc.rgb_ele_order = LCD_BGR_ORDER ? LCD_RGB_ELEMENT_ORDER_BGR : LCD_RGB_ELEMENT_ORDER_RGB;
  pc.bits_per_pixel = 16;
  e = esp_lcd_new_panel_st7789(s_io, &pc, &s_panel);
  if (e != ESP_OK) { Serial.printf("[LCD] new_panel_st7789 failed: %s\n", esp_err_to_name(e)); return false; }

  esp_lcd_panel_reset(s_panel);
  esp_lcd_panel_init(s_panel);
  esp_lcd_panel_invert_color(s_panel, LCD_INVERT_COLORS);
  esp_lcd_panel_swap_xy(s_panel, LCD_SWAP_XY);
  esp_lcd_panel_mirror(s_panel, LCD_MIRROR_X, LCD_MIRROR_Y);
  esp_lcd_panel_disp_on_off(s_panel, true);
  Serial.printf("[LCD] ST7789 up: %dx%d  spi=%d MHz  invert=%d bgr=%d mirrorX=%d mirrorY=%d\n",
                LCD_W, LCD_H, LCD_SPI_HZ / 1000000, LCD_INVERT_COLORS, LCD_BGR_ORDER, LCD_MIRROR_X, LCD_MIRROR_Y);
  return true;
}

void lcdTestPattern(uint32_t holdMs) {
  if (!s_panel) return;
  const int rows = 16;                                  // lines per transfer
  uint16_t *buf = (uint16_t *)heap_caps_malloc(LCD_W * rows * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  if (!buf) { Serial.println("[LCD] test pattern: no DMA memory"); return; }
  // RGB565 values as the panel receives them (byte-swapped for the SPI wire order).
  auto sw = [](uint16_t v) -> uint16_t { return (uint16_t)((v << 8) | (v >> 8)); };
  const uint16_t col[5] = { sw(0xF800), sw(0x07E0), sw(0x001F), sw(0xFFFF), sw(0x0000) };
  s_testMode = true;
  for (int y = 0; y < LCD_H; y += rows) {
    int band = y * 5 / LCD_H; if (band > 4) band = 4;
    int h = (y + rows <= LCD_H) ? rows : (LCD_H - y);
    for (int i = 0; i < LCD_W * h; i++) buf[i] = col[band];
    s_testBusy = true;
    esp_lcd_panel_draw_bitmap(s_panel, 0, y, LCD_W, y + h, buf);
    uint32_t t0 = millis();
    while (s_testBusy && millis() - t0 < 200) delay(1);
  }
  s_testMode = false;
  delay(holdMs);
  heap_caps_free(buf);
}
