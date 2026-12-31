#include "discovery.h"
#include "announce.h"
#include "net_manager.h"
#include "pm_config.h"
#include "pm_tunables.h"
#include "printer_hub.h"
#include <AsyncUDP.h>
#include <atomic>
#include <strings.h>

namespace pm {

static AsyncUDP s_udpBcast;                      // UDP 2021: where the printers' announcements arrive (measured on the P2S)
static AsyncUDP s_udpSsdp;                       // SSDP group 239.255.255.250:1990, named in the announcement itself
static bool s_listening = false, s_tried = false;
static uint32_t s_wifiEpoch = 0;
static uint32_t s_listenSince = 0;               // time of the last attempt to start the listener
static const uint32_t kFirstWaitMs = 6000;      // a switched-on printer announces itself about every 5 s
static const uint32_t kListenRetryMs = 10000;   // neither port could be opened: pause before the next attempt
static std::atomic<uint32_t> s_packets{0}, s_bambu{0}, s_others{0};

struct Seen {
  bool have = false;                             // an announcement with an address arrived
  char ip[16] = {0};
  char model[12] = {0}, connect[12] = {0};
  uint32_t lastMs = 0;
  bool heard = false;
  bool kick = false;
};
static Seen s_seen[SLOTS];
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

// AsyncUDP task. Small and bounded: parse, update the table, tell the hub.
static void onPacket(AsyncUDPPacket &p) {
  static char buf[1024];                         // only this task runs here
  size_t n = p.length();
  if (n >= sizeof buf) n = sizeof buf - 1;
  memcpy(buf, p.data(), n);
  buf[n] = 0;
  s_packets++;
  char src[16];
  snprintf(src, sizeof src, "%s", p.remoteIP().toString().c_str());
  Announce a;
  if (!parseAnnounce(buf, n, src, a)) return;
  s_bambu++;
  const MonitorCfg &c = cfg();
  for (int i = 0; i < SLOTS; i++) {
    const PrinterCfg &pc = c.pr[i];
    if (!pc.valid || strcasecmp(pc.serial, a.serial) != 0) continue;
    const uint32_t now = nowMs();
    const bool wasOff = hubSeemsOff((Slot)i);
    portENTER_CRITICAL(&s_mux);
    Seen &s = s_seen[i];
    const bool moved = a.ip[0] && strcmp(s.ip, a.ip) != 0 && (s.have || strcmp(pc.host, a.ip) != 0);
    if (a.ip[0]) { memcpy(s.ip, a.ip, sizeof s.ip); s.have = true; }
    memcpy(s.model, a.model, sizeof s.model);
    memcpy(s.connect, a.connect, sizeof s.connect);
    s.lastMs = now; s.heard = true;
    if (moved || wasOff) s.kick = true;
    portEXIT_CRITICAL(&s_mux);
    hubOnHeard((Slot)i);
    return;
  }
  s_others++;
}

void discoveryTick() {
  const MonitorCfg &c = cfg();
  if (c.demo || !c.wifiValid) return;
  if (!netWifiUp()) return;                      // while Wi-Fi is down the pages say so; presence is restarted on reconnect
  const uint32_t epoch = netWifiUpSinceMs();
  if (s_tried && epoch == s_wifiEpoch) {         // same Wi-Fi session as the last attempt
    if (s_listening || (uint32_t)(nowMs() - s_listenSince) < kListenRetryMs) return;
  }
  s_udpBcast.close(); s_udpSsdp.close();
  const bool okB = s_udpBcast.listen(2021);
  if (okB) s_udpBcast.onPacket(onPacket);
  const bool okS = s_udpSsdp.listenMulticast(IPAddress(239, 255, 255, 250), 1990);
  if (okS) s_udpSsdp.onPacket(onPacket);
  s_listening = okB || okS;
  s_tried = true;
  s_wifiEpoch = epoch;
  s_listenSince = nowMs();
  portENTER_CRITICAL(&s_mux);
  for (int i = 0; i < SLOTS; i++) s_seen[i].heard = false;   // the addresses are kept: still the best guess
  portEXIT_CRITICAL(&s_mux);
  if (s_listening) hubOnListening();
  Serial.printf("[DISC] listening for printer announcements: UDP 2021 %s, SSDP 1990 %s\n", okB ? "ok" : "FAILED", okS ? "ok" : "FAILED");
}

bool discoveryHostFor(Slot s, char *out, size_t n) {
  const PrinterCfg &pc = cfg().pr[s];
  // Without an identity check an announced address could hand the access code to an impostor: then only the configured address is used.
  if (pc.tls != TlsMode::InsecureDiag) {
    portENTER_CRITICAL(&s_mux);
    const bool have = s_seen[s].have;
    char ip[16]; memcpy(ip, s_seen[s].ip, sizeof ip);
    portEXIT_CRITICAL(&s_mux);
    if (have) { snprintf(out, n, "%s", ip); return strcmp(ip, pc.host) != 0; }
  }
  snprintf(out, n, "%s", pc.host);
  return false;
}

bool discoveryTakeKick(Slot s) {
  portENTER_CRITICAL(&s_mux);
  const bool k = s_seen[s].kick;
  s_seen[s].kick = false;
  portEXIT_CRITICAL(&s_mux);
  return k;
}

bool discoveryWaitFirst(Slot s) {
  if (cfg().pr[s].tls == TlsMode::InsecureDiag) return false;       // announced addresses are not used then
  if (!netWifiUp()) return false;
  if (!s_tried) return true;                                             // listener about to start (main loop)
  if (!s_listening) return false;                                        // it could not start: nothing to wait for
  portENTER_CRITICAL(&s_mux);
  const bool heard = s_seen[s].heard;
  portEXIT_CRITICAL(&s_mux);
  return !heard && (uint32_t)(nowMs() - s_listenSince) < kFirstWaitMs;
}

DiscoveryInfo discoveryInfo(Slot s) {
  DiscoveryInfo d;
  d.listening = s_listening;
  d.packets = s_packets; d.bambu = s_bambu; d.others = s_others;
  portENTER_CRITICAL(&s_mux);
  const Seen &x = s_seen[s];
  d.heard = x.heard; d.lastMs = x.lastMs;
  d.movedFromConfig = x.have && strcmp(x.ip, cfg().pr[s].host) != 0;
  memcpy(d.model, x.model, sizeof d.model);
  memcpy(d.connect, x.connect, sizeof d.connect);
  portEXIT_CRITICAL(&s_mux);
  return d;
}

}  // namespace pm
