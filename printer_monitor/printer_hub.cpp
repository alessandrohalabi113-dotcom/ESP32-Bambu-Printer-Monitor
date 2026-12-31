#include "printer_hub.h"
#include "net_manager.h"
#include "pm_config.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

namespace pm {

static PrinterState g_st[SLOTS];
static EventDetector g_det[SLOTS];
static NotifCenter g_nc;
static Slot g_visible = SLOT_P2S;
static uint32_t g_stackFree[SLOTS] = {0, 0};
static SemaphoreHandle_t g_mx = nullptr;

struct Lock {
  Lock() { xSemaphoreTake(g_mx, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(g_mx); }
};

void hubInit() {
  if (!g_mx) g_mx = xSemaphoreCreateMutex();
  Lock l;
  const MonitorCfg &c = cfg();
  const uint32_t now = nowMs();
  for (int i = 0; i < SLOTS; i++) {
    g_st[i].init((Slot)i, c.pr[i].model, c.pr[i].name);
    g_det[i].init((Slot)i, now);
  }
  g_nc.init();
  g_visible = SLOT_P2S;
}

void hubOnPhase(Slot s, ConnPhase p) { Lock l; g_st[s].onPhase(p, nowMs()); }
void hubOnConnected(Slot s) { Lock l; g_st[s].onConnected(nowMs()); }
void hubOnDisconnected(Slot s) { Lock l; g_st[s].onDisconnected(nowMs()); }
void hubOnFail(Slot s, FailKind k, int32_t detail, uint32_t tlsFlags) { Lock l; g_st[s].onFail(k, detail, tlsFlags, nowMs()); }

void hubApply(Slot s, const Delta &d) {
  const WallClock wall = netWall();
  Lock l;
  const uint32_t now = nowMs();
  ApplyInfo info = g_st[s].applyDelta(d, now, wall);
  Event ev[2];
  int n = g_det[s].onDelta(g_st[s], info, now, ev);
  for (int i = 0; i < n; i++) g_nc.post(ev[i], g_visible);
}

void hubCountParseFailure(Slot s, bool noMemory) {
  Lock l;
  if (noMemory) g_st[s].ctr.rxNoMem++; else g_st[s].ctr.rxBadJson++;
}

void hubSetAsmCounters(Slot s, const Counters &a) {
  Lock l;
  Counters &c = g_st[s].ctr;
  c.rxOversize = a.rxOversize; c.rxFragErr = a.rxFragErr; c.rxTopicReject = a.rxTopicReject;
  if (a.maxMsgBytes > c.maxMsgBytes) c.maxMsgBytes = a.maxMsgBytes;
}

uint32_t hubAttemptCount(Slot s) { Lock l; return g_st[s].conn.attempt; }
bool hubEverConnected(Slot s) { Lock l; return g_st[s].conn.everConnected; }
bool hubProbeDue(Slot s, bool &v, bool &p) { Lock l; return g_st[s].probeDue(nowMs(), v, p); }
void hubProbeSent(Slot s, bool v, bool p) { Lock l; g_st[s].probeSent(nowMs(), v, p); }
bool hubSilentTooLong(Slot s) { Lock l; return g_st[s].silentTooLong(nowMs()); }
void hubNoteTaskStack(Slot s, uint32_t freeBytes) { Lock l; g_stackFree[s] = freeBytes; }
uint32_t hubTaskStackFree(Slot s) { Lock l; return g_stackFree[s]; }

void hubOnListening() { Lock l; const uint32_t now = nowMs(); for (int i = 0; i < SLOTS; i++) g_st[i].onListening(now); }
void hubOnHeard(Slot s) { Lock l; g_st[s].onHeard(nowMs()); }
bool hubSeemsOff(Slot s) { Lock l; return g_st[s].seemsOff(nowMs()); }

void hubView(Slot s, PrinterView &out) {
  const WallClock wall = netWall();
  Lock l;
  makeView(g_st[s], nowMs(), wall, out);
}

void hubTick() {
  Lock l;
  const uint32_t now = nowMs();
  for (int i = 0; i < SLOTS; i++) {
    Event ev[2];
    int n = g_det[i].tick(g_st[i], now, ev);
    for (int k = 0; k < n; k++) g_nc.post(ev[k], g_visible);
    if (deriveLink(g_st[i], now) == Link::Live) g_nc.clearKind((Slot)i, EventKind::ConnLost);   // recovered: the notice goes away by itself
  }
}

void hubSetVisible(Slot s) { Lock l; g_visible = s; }
bool hubBanner(Slot visible, Banner &out) {
  Lock l;
  const Banner *b = g_nc.forPage(visible);
  if (!b) return false;
  out = *b;
  return true;
}
bool hubDot(Slot s) { Lock l; return g_nc.dotFor(s); }
void hubDismiss(Slot s) { Lock l; g_nc.dismiss(s); }
void hubAcknowledge(Slot s) { Lock l; g_nc.acknowledge(s); }

}  // namespace pm
