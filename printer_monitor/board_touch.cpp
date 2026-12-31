#include "board_touch.h"
#include "board_config.h"
#include <Wire.h>

// ---- CST3530 command words ----------------------------------------------------------------------
// Read/clear protocol identical in SensorLib TouchDrvCST3530 and Waveshare's esp_lcd_touch_cst3530.c: read 32
// bytes after CMD_READ, byte 2 must be 0xFF, checksum = 0x55 + sum of the point bytes starting at byte 4
// (compared with bytes 0-1, little endian), and CMD_CLEAR is sent after EVERY read.
static const uint32_t CMD_READ  = 0xD0070000;
static const uint32_t CMD_INFO  = 0xD0030000;
static const uint32_t CMD_CLEAR = 0xD00002AB;
static const int      REPORT_LEN = 32;
static const uint32_t HOLD_MS = 150;                // keep "pressed" this long without a new report
static const uint32_t POLL_IDLE_MS = 50;            // safety poll when nothing is pressed (INT edge / low also triggers a read)
static const uint32_t POLL_DOWN_MS = 10;            // poll while a finger is down
static const int      FAILS_BEFORE_RESTART = 40;    // consecutive failed reads before the bus + chip are restarted

static uint8_t  s_addr = 0;
static bool     s_present = false;
static bool     s_useRepStart = true;               // repeated-start vs stop+start; auto-detected
static int      s_resX = LCD_W, s_resY = LCD_H;
static TouchCal s_cal = {0, 0, 1, 0, 1, 0};

static bool     s_down = false;
static int      s_rawX = 0, s_rawY = 0;
static uint32_t s_lastPointMs = 0, s_lastPollMs = 0;
static int16_t  s_curX = 0, s_curY = 0;

static volatile uint32_t s_intEdges = 0;            // INT level changes, counted in the ISR
static uint32_t s_edgesSeen = 0;
static uint32_t s_reads = 0, s_i2cFail = 0, s_noData = 0, s_badSum = 0, s_downs = 0, s_restarts = 0, s_usMax = 0;
static int      s_failRun = 0;

static void IRAM_ATTR onTouchInt() { s_intEdges = s_intEdges + 1; }

static bool writeCmd(uint8_t addr, uint32_t cmd) {
  uint8_t w[4] = { (uint8_t)(cmd >> 24), (uint8_t)(cmd >> 16), (uint8_t)(cmd >> 8), (uint8_t)cmd };
  Wire1.beginTransmission(addr);
  Wire1.write(w, 4);
  return Wire1.endTransmission() == 0;
}

static bool readCmd(uint8_t addr, uint32_t cmd, uint8_t *rb, size_t n) {
  uint8_t w[4] = { (uint8_t)(cmd >> 24), (uint8_t)(cmd >> 16), (uint8_t)(cmd >> 8), (uint8_t)cmd };
  for (int attempt = 0; attempt < 2; attempt++) {
    bool rs = attempt == 0 ? s_useRepStart : !s_useRepStart;
    Wire1.beginTransmission(addr);
    Wire1.write(w, 4);
    uint8_t e = Wire1.endTransmission(rs ? false : true);
    if (e != 0) continue;
    size_t got = Wire1.requestFrom((uint16_t)addr, (size_t)n, true);
    if (got == n) {
      for (size_t i = 0; i < n; i++) rb[i] = (uint8_t)Wire1.read();
      s_useRepStart = rs;
      return true;
    }
    while (Wire1.available()) Wire1.read();
  }
  return false;
}

static bool probe(uint8_t a) {
  Wire1.beginTransmission(a);
  return Wire1.endTransmission() == 0;
}

// Waveshare's driver drives INT as an output LOW before and during the RST pulse, then turns it back into an input.
static void hwReset() {
  pinMode(PIN_TP_RST, OUTPUT);
  digitalWrite(PIN_TP_RST, HIGH);
  pinMode(PIN_TP_INT, OUTPUT); digitalWrite(PIN_TP_INT, LOW);
  delay(10);
  digitalWrite(PIN_TP_RST, LOW);  delay(10);
  digitalWrite(PIN_TP_RST, HIGH); delay(10);
  pinMode(PIN_TP_INT, INPUT_PULLUP);
  delay(60);
}

static bool identify() {
  const uint8_t cand[2] = { TOUCH_ADDR_A, TOUCH_ADDR_B };
  for (int tries = 0; tries < 5; tries++) {
    for (int i = 0; i < 2; i++) {
      if (!probe(cand[i])) continue;
      uint8_t info[50] = {0};
      if (!readCmd(cand[i], CMD_INFO, info, sizeof info)) continue;
      if (info[2] == 0xCA && info[3] == 0xCA) {
        s_addr = cand[i];
        int rx = (info[29] << 8) | info[28], ry = (info[31] << 8) | info[30];
        if (rx >= 100 && rx <= 4000 && ry >= 100 && ry <= 4000) { s_resX = rx; s_resY = ry; }
        Serial.printf("[TOUCH] CST3530 found at 0x%02X  resolution %dx%d\n", s_addr, s_resX, s_resY);
        return true;
      }
    }
    delay(20);
  }
  return false;
}

static void busBegin() {
  Wire1.begin(PIN_TP_SDA, PIN_TP_SCL, TOUCH_I2C_HZ);
  Wire1.setTimeOut(30);
}

bool touchInit() {
  pinMode(PIN_TP_INT, INPUT_PULLUP);
  busBegin();
  hwReset();
  s_present = identify();
  if (s_present) {
    s_intEdges = 0; s_edgesSeen = 0;
    attachInterrupt(PIN_TP_INT, onTouchInt, CHANGE);
  } else {
    Serial.println("[TOUCH] CST3530 did NOT identify itself - is this a V2 board? Touch will not work.");
  }
  return s_present;
}

static void restartChip() {
  s_restarts++;
  Serial.printf("[TOUCH] %d failed reads in a row - restarting bus + chip (restart #%lu)\n", s_failRun, (unsigned long)s_restarts);
  detachInterrupt(PIN_TP_INT);
  Wire1.end();
  delay(5);
  busBegin();
  hwReset();
  identify();
  attachInterrupt(PIN_TP_INT, onTouchInt, CHANGE);
  s_failRun = 0;
}

bool touchPresent() { return s_present; }
void touchRaw(int &rx, int &ry) { rx = s_rawX; ry = s_rawY; }
void touchSetCal(const TouchCal &c) { s_cal = c; }
TouchCal touchGetCal() { return s_cal; }

TouchStats touchStats() {
  TouchStats s = {};
  s.reads = s_reads; s.i2cFail = s_i2cFail; s.noData = s_noData; s.badSum = s_badSum; s.downs = s_downs;
  s.restarts = s_restarts; s.readUsMax = s_usMax; s.present = s_present; s.addr = s_addr; s.calibrated = s_cal.valid;
  return s;
}

static void mapPoint(int rx, int ry, int &sx, int &sy) {
  float x, y;
  if (s_cal.valid) {
    float u = s_cal.swap ? (float)ry : (float)rx;
    float v = s_cal.swap ? (float)rx : (float)ry;
    x = s_cal.sx * u + s_cal.ox;
    y = s_cal.sy * v + s_cal.oy;
  } else {
    x = (float)rx * LCD_W / (float)s_resX;
    y = (float)ry * LCD_H / (float)s_resY;
  }
  if (x < 0) x = 0;
  if (x > LCD_W - 1) x = LCD_W - 1;
  if (y < 0) y = 0;
  if (y > LCD_H - 1) y = LCD_H - 1;
  sx = (int)(x + 0.5f); sy = (int)(y + 0.5f);
}

// Reads one report. Returns: 1 = finger down (rx, ry set), 0 = explicit release, -1 = no new data / error.
static int readReport(int &rx, int &ry) {
  uint8_t b[REPORT_LEN] = {0};
  uint32_t t0 = micros();
  bool ok = readCmd(s_addr, CMD_READ, b, sizeof b);
  uint32_t dt = micros() - t0;
  s_reads++; if (dt > s_usMax) s_usMax = dt;
  if (!ok) {
    s_i2cFail++; s_failRun++;
    writeCmd(s_addr, CMD_CLEAR);
    return -1;
  }
  s_failRun = 0;
  if (b[2] != 0xFF) {                                                     // nothing new
    s_noData++;
    writeCmd(s_addr, CMD_CLEAR);
    return -1;
  }
  int num = b[3] & 0x0F, key = (b[3] & 0xF0) >> 4;
  int result = 0, ev = -1;
  if (num > 0 && num <= 5) {
    int len = (key + num) * 5;
    uint16_t sum = 0x55;
    if (4 + len <= REPORT_LEN) {
      for (int i = 0; i < len; i++) sum += b[4 + i];
      bool sumOk = sum == (uint16_t)(b[0] | (b[1] << 8));
      if (sumOk) {
        for (int i = 0; i < num; i++) {
          int idx = (key + i) * 5;
          if (idx + 8 >= REPORT_LEN) break;
          ev = b[idx + 8] >> 4;
          if (ev != 0) {
            rx = b[idx + 4] + ((b[idx + 7] & 0x0F) << 8);
            ry = b[idx + 5] + ((b[idx + 7] & 0xF0) << 4);
            result = 1;
            break;
          }
        }
      } else { s_badSum++; result = -1; }
    } else result = -1;
  }
  writeCmd(s_addr, CMD_CLEAR);
  return result;
}

bool touchPoll(int16_t &x, int16_t &y) {
  uint32_t now = millis();
  if (s_present) {
    uint32_t edges = s_intEdges;
    bool intLow = digitalRead(PIN_TP_INT) == LOW;
    bool edge = edges != s_edgesSeen;
    uint32_t every = s_down ? POLL_DOWN_MS : POLL_IDLE_MS;
    bool due = (now - s_lastPollMs >= every);
    if (intLow || edge || due) {
      s_edgesSeen = edges;
      s_lastPollMs = now;
      int rx = 0, ry = 0;
      int r = readReport(rx, ry);
      if (r == 1) {
        s_downs++;
        s_rawX = rx; s_rawY = ry;
        int mx, my; mapPoint(rx, ry, mx, my);
        s_curX = (int16_t)mx; s_curY = (int16_t)my;
        s_lastPointMs = now;
        s_down = true;
      } else if (r == 0) {
        s_down = false;
      }
      if (s_failRun >= FAILS_BEFORE_RESTART) restartChip();
    }
    if (s_down && now - s_lastPointMs > HOLD_MS) s_down = false;
  }
  x = s_curX; y = s_curY;
  return s_down;
}

bool touchComputeCal(const int rx[4], const int ry[4], const int sx[4], const int sy[4], TouchCal &out) {
  // order: 0 = top-left, 1 = top-right, 2 = bottom-left, 3 = bottom-right
  int dxTop = abs(rx[1] - rx[0]) + abs(rx[3] - rx[2]);
  int dyTop = abs(ry[1] - ry[0]) + abs(ry[3] - ry[2]);
  bool swap = dyTop > dxTop;
  float u[4], v[4];
  for (int i = 0; i < 4; i++) { u[i] = swap ? ry[i] : rx[i]; v[i] = swap ? rx[i] : ry[i]; }
  float uL = (u[0] + u[2]) / 2, uR = (u[1] + u[3]) / 2;
  float vT = (v[0] + v[1]) / 2, vB = (v[2] + v[3]) / 2;
  float xL = (sx[0] + sx[2]) / 2.0f, xR = (sx[1] + sx[3]) / 2.0f;
  float yT = (sy[0] + sy[1]) / 2.0f, yB = (sy[2] + sy[3]) / 2.0f;
  if (fabsf(uR - uL) < 40 || fabsf(vB - vT) < 40) return false;
  out.valid = 1; out.swap = swap ? 1 : 0;
  out.sx = (xR - xL) / (uR - uL); out.ox = xL - out.sx * uL;
  out.sy = (yB - yT) / (vB - vT); out.oy = yT - out.sy * vT;
  return touchCalPlausible(out);
}

bool touchCalPlausible(const TouchCal &c) {
  // The old project's 0.1.1 stored a bogus calibration (scale 1.5-1.7) that made taps land in the wrong place;
  // on this panel raw units are ~ screen pixels, so insist on a scale near 1 and no axis swap.
  if (!c.valid || c.swap) return false;
  return fabsf(c.sx) > 0.7f && fabsf(c.sx) < 1.4f && fabsf(c.sy) > 0.7f && fabsf(c.sy) < 1.4f && c.sx > 0 && c.sy > 0;
}
