#include "net_manager.h"
#include "pm_config.h"
#include "pm_build.h"
#include "pm_format.h"
#include "tls_trust.h"
#include <WiFi.h>
#include <atomic>
#include <stdlib.h>
#include <time.h>
#include "esp_sntp.h"
#include "esp_timer.h"

namespace pm {

static std::atomic<bool> s_synced{false};                    // set by the SNTP task, read by the UI / MQTT tasks
static bool s_started = false, s_wasUp = false;
static uint32_t s_upSince = 0, s_lastBegin = 0, s_downSince = 0, s_attempts = 0;
static char s_status[40] = "not started";

uint32_t nowMs() { return (uint32_t)(esp_timer_get_time() / 1000ULL); }

static void onTimeSync(struct timeval *) {                   // lwIP/SNTP task context: set the flag only
  s_synced.store(true);
}

static void sntpStart() {
  esp_sntp_stop();
  esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
  esp_sntp_setservername(0, PM_NTP_SERVER_1);
  esp_sntp_setservername(1, PM_NTP_SERVER_2);
  esp_sntp_setservername(2, PM_NTP_SERVER_3);
  sntp_set_time_sync_notification_cb(onTimeSync);
  esp_sntp_init();
}

// The C library knows PM_TIMEZONE's rules, daylight saving included; pm_format only needs the offset at a given moment.
static int32_t zoneOffset(int64_t epochUtc) {
  const time_t t = (time_t)epochUtc;
  struct tm local, utc;
  localtime_r(&t, &local);
  gmtime_r(&t, &utc);
  return utcOffsetFromTm(local, utc);
}

void netInit() {
  setenv("TZ", PM_TIMEZONE, 1);
  tzset();
  setUtcOffsetFn(zoneOffset);
  const MonitorCfg &c = cfg();
  if (c.demo) { snprintf(s_status, sizeof s_status, "demo (no network)"); return; }
  if (!c.wifiValid) { snprintf(s_status, sizeof s_status, c.ssid[0] ? "Wi-Fi settings invalid" : "no Wi-Fi credentials"); return; }
  WiFi.persistent(false);                                    // never write credentials to flash
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);                                      // USB powered: keep the radio awake for steady MQTT
  WiFi.setAutoReconnect(true);
  WiFi.begin(c.ssid, c.pass[0] ? c.pass : nullptr);
  s_started = true; s_attempts = 1; s_lastBegin = nowMs();
  snprintf(s_status, sizeof s_status, "connecting");
}

void netTick() {
  if (!s_started) return;
  const uint32_t now = nowMs();
  const bool up = WiFi.status() == WL_CONNECTED;
  if (up && !s_wasUp) {
    s_upSince = now; s_downSince = 0;
    snprintf(s_status, sizeof s_status, "connected");
    sntpStart();                                             // (re)start SNTP on every new link
  } else if (!up && s_wasUp) {
    s_downSince = now; s_upSince = 0;
    snprintf(s_status, sizeof s_status, "link lost, reconnecting");
  } else if (!up) {
    if (!s_downSince) s_downSince = now;
    if ((uint32_t)(now - s_lastBegin) > 20000UL) {           // the stack's auto-reconnect has not worked for 20 s: restart the attempt
      WiFi.disconnect(false, false);
      WiFi.begin(cfg().ssid, cfg().pass[0] ? cfg().pass : nullptr);
      s_lastBegin = now; s_attempts++;
      snprintf(s_status, sizeof s_status, "connecting (attempt %lu)", (unsigned long)s_attempts);
    }
  }
  s_wasUp = up;
  tlsSetClockSynced(s_synced);
}

bool netWifiUp() { return s_started && WiFi.status() == WL_CONNECTED; }
uint32_t netWifiUpSinceMs() { return netWifiUp() ? s_upSince : 0; }
int netRssi() { return netWifiUp() ? WiFi.RSSI() : 0; }
bool netClockValid() { return s_synced; }
const char *netStatusText() { return s_status; }
uint32_t netConnectAttempts() { return s_attempts; }

bool netAddrInfo(char *ip, size_t ipN, char *mask, size_t maskN, char *gw, size_t gwN) {
  if (ip && ipN) ip[0] = 0;
  if (mask && maskN) mask[0] = 0;
  if (gw && gwN) gw[0] = 0;
  if (!netWifiUp()) return false;
  if (ip) snprintf(ip, ipN, "%s", WiFi.localIP().toString().c_str());
  if (mask) snprintf(mask, maskN, "%s", WiFi.subnetMask().toString().c_str());
  if (gw) snprintf(gw, gwN, "%s", WiFi.gatewayIP().toString().c_str());
  return true;
}

WallClock netWall() {
  WallClock w;
  if (s_synced) {
    time_t t = time(nullptr);
    if (t > 1767225600) { w.valid = true; w.epochUtc = (int64_t)t; }      // after 2026-01-01; the SYNC FLAG is what makes it valid
  }
  return w;
}

}  // namespace pm
