#include "printer_client.h"
#include "conn_classify.h"
#include "msg_assembler.h"
#include "telemetry_parser.h"
#include "printer_hub.h"
#include "net_manager.h"
#include "tls_trust.h"
#include "diag.h"
#include "discovery.h"
#include "pm_config.h"
#include "pm_format.h"
#include "pm_tunables.h"
#include "mqtt_client.h"
#include "esp_heap_caps.h"
#include "esp_random.h"
#include <atomic>
#include <new>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

namespace pm {

// The ONLY payloads this firmware ever publishes (both read-only requests; see docs/PROTOCOL.md).
static const char kReqGetVersion[] = "{\"info\":{\"sequence_id\":\"0\",\"command\":\"get_version\"}}";
static const char kReqPushAll[] = "{\"pushing\":{\"sequence_id\":\"0\",\"command\":\"pushall\",\"version\":1,\"push_target\":1}}";

enum class RtState : uint8_t { Init, WaitNet, Connecting, Up, Backoff, Dead };
enum class EvType : uint8_t { Connected, Disconnected, Error };

struct RtEvent { EvType type; };

struct Rt {
  Slot slot = SLOT_P2S;
  RtState st = RtState::Init;
  esp_mqtt_client_handle_t h = nullptr;
  uint32_t stateSince = 0, retryAt = 0, startedAt = 0;
  char *rx = nullptr; size_t rxCap = 0; bool rxPsram = false;
  MsgAssembler asmb; Counters asmCtr;
  Delta *delta = nullptr;                        // parse target, heap (about 1 KB; keep it off the MQTT task's stack)
  char topic[40] = {0}, reqTopic[40] = {0}, clientId[24] = {0};
  char host[64] = {0};                           // address of the current / last attempt (configured, or announced by the printer)
  bool hostAnnounced = false;
  QueueHandle_t q = nullptr;
  std::atomic<bool> capture{false};          // set by the console task, consumed by this printer's MQTT task
  std::atomic<bool> stackNoted{false};
  char status[96] = "starting";
  uint32_t lastProbeLog = 0;
};

static Rt g_rt[SLOTS];
static TaskHandle_t g_sup = nullptr;
static std::atomic<bool> g_run{false};
static portMUX_TYPE g_statusMux = portMUX_INITIALIZER_UNLOCKED;       // protects the short status strings (written by MQTT tasks, read by the UI)

static const size_t kMinFreeBlock = 24 * 1024;     // a TLS session needs two ~17 KB records buffers; refuse to start without room
static const uint32_t kAllocRetryMs = 10000;       // no memory for the message buffers: try again after this

// ---- MQTT event handler (runs in the esp-mqtt task of that printer) -----------------------------------------------
static void setStatus(Rt *r, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void setStatus(Rt *r, const char *fmt, ...) {
  char tmp[sizeof r->status];
  va_list ap; va_start(ap, fmt);
  vsnprintf(tmp, sizeof tmp, fmt, ap);
  va_end(ap);
  portENTER_CRITICAL(&g_statusMux);
  memcpy(r->status, tmp, sizeof tmp);
  portEXIT_CRITICAL(&g_statusMux);
}

static void handleData(Rt *r, esp_mqtt_event_handle_t ev) {
  AsmStatus a = r->asmb.feed(ev->topic, (size_t)(ev->topic ? ev->topic_len : 0), ev->data, (size_t)ev->data_len,
                             (size_t)ev->current_data_offset, (size_t)ev->total_data_len);
  if (a == AsmStatus::Complete) {
    if (r->capture.exchange(false)) { diagCapture(r->slot, r->asmb.data(), r->asmb.length()); }
    ParseResult pr = parseReport(r->asmb.data(), r->asmb.length(), *r->delta);
    if (pr == ParseResult::Ok) hubApply(r->slot, *r->delta);
    else hubCountParseFailure(r->slot, pr == ParseResult::NoMemory);
    hubSetAsmCounters(r->slot, r->asmCtr);
  } else if (a == AsmStatus::DroppedTopic || a == AsmStatus::DroppedOversize || a == AsmStatus::DroppedFrag) {
    hubSetAsmCounters(r->slot, r->asmCtr);
  }
  if (a == AsmStatus::Complete && !r->stackNoted.exchange(true)) {            // one-off: how much stack did the first full parse leave?
    hubNoteTaskStack(r->slot, (uint32_t)uxTaskGetStackHighWaterMark(nullptr));
  }
}

static void onMqttEvent(void *arg, esp_event_base_t, int32_t id, void *data) {
  Rt *r = (Rt *)arg;
  esp_mqtt_event_handle_t ev = (esp_mqtt_event_handle_t)data;
  switch ((esp_mqtt_event_id_t)id) {
    case MQTT_EVENT_CONNECTED: {
      hubOnConnected(r->slot);                                            // before any DATA event of this connection
      if (esp_mqtt_client_subscribe_single(r->h, r->topic, 0) < 0) {      // not even sent: without a subscription no report can ever arrive
        hubOnFail(r->slot, FailKind::BrokerRefused, 0, 0);
        setStatus(r, "subscribe request could not be sent");
        RtEvent e{EvType::Error}; xQueueSend(r->q, &e, 0);
        break;
      }
      RtEvent e{EvType::Connected}; xQueueSend(r->q, &e, 0);
      break;
    }
    case MQTT_EVENT_DISCONNECTED: {
      hubOnDisconnected(r->slot);
      RtEvent e{EvType::Disconnected}; xQueueSend(r->q, &e, 0);
      break;
    }
    case MQTT_EVENT_ERROR: {
      RawConnError ce;
      if (ev && ev->error_handle) {
        const esp_mqtt_error_codes_t *eh = ev->error_handle;
        switch (eh->error_type) {
          case MQTT_ERROR_TYPE_TCP_TRANSPORT: ce.source = ErrSource::Transport; break;
          case MQTT_ERROR_TYPE_CONNECTION_REFUSED: ce.source = ErrSource::ConnectRefused; break;
          case MQTT_ERROR_TYPE_SUBSCRIBE_FAILED: ce.source = ErrSource::SubscribeFailed; break;
          default: ce.source = ErrSource::None; break;
        }
        ce.espTlsErr = (int32_t)eh->esp_tls_last_esp_err;
        ce.tlsStackErr = eh->esp_tls_stack_err;
        ce.verifyFlags = (uint32_t)eh->esp_tls_cert_verify_flags;
        ce.connectRc = (int32_t)eh->connect_return_code;
        ce.sockErrno = eh->esp_transport_sock_errno;
      }
      FailKind k = classifyConnError(ce);
      TlsDiag td = tlsDiag(r->slot);
      uint32_t flags = ce.verifyFlags ? ce.verifyFlags : td.flags;
      int32_t detail = ce.source == ErrSource::ConnectRefused ? ce.connectRc : (ce.sockErrno ? ce.sockErrno : ce.espTlsErr);
      hubOnFail(r->slot, k, detail, flags);
      setStatus(r, "%s (tls=0x%x stack=-0x%x sock=%d rc=%d)", failKindName(k), (unsigned)ce.espTlsErr, (unsigned)(-ce.tlsStackErr),
                (int)ce.sockErrno, (int)ce.connectRc);
      RtEvent e{EvType::Error}; xQueueSend(r->q, &e, 0);
      break;
    }
    case MQTT_EVENT_DATA:
      handleData(r, ev);
      break;
    default:
      break;                                                              // SUBACK, PUBACK, BEFORE_CONNECT ... never refresh telemetry
  }
}

// ---- client lifecycle (supervisor task only) -------------------------------------------------------------------------
// All or nothing: on failure nothing stays allocated, so the call can simply be repeated later.
static bool allocBuffers(Rt *r) {
  const bool psram = heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0;
  size_t cap = psram ? PM_MAX_MSG_BYTES_PSRAM : PM_MAX_MSG_BYTES_INTERNAL;
  char *rx = nullptr;
  while (cap >= 8192) {
    rx = (char *)heap_caps_malloc(cap + 1, psram ? MALLOC_CAP_SPIRAM : MALLOC_CAP_8BIT);
    if (rx) break;
    cap /= 2;
  }
  if (!rx) return false;
  Delta *delta = new (std::nothrow) Delta();
  if (!delta) { heap_caps_free(rx); return false; }
  r->rx = rx; r->rxCap = cap; r->rxPsram = psram; r->delta = delta;
  r->asmb.init(r->rx, r->rxCap, r->topic, &r->asmCtr);
  return true;
}

static void teardown(Rt *r) {
  if (r->h) {
    esp_mqtt_client_stop(r->h);
    esp_mqtt_client_destroy(r->h);
    r->h = nullptr;
  }
  r->asmb.reset();
  RtEvent e; while (xQueueReceive(r->q, &e, 0) == pdTRUE) {}
}

static bool startClient(Rt *r) {
  const PrinterCfg &pc = cfg().pr[r->slot];
  char host[sizeof r->host];
  const bool announced = discoveryHostFor(r->slot, host, sizeof host);
  if (strcmp(host, r->host) != 0 && announced)
    Serial.printf("[NET] %s: using the address the printer announced (it differs from monitor_config.h - a DHCP reservation in the router keeps it fixed)\n", pc.name);
  memcpy(r->host, host, sizeof r->host);
  r->hostAnnounced = announced;
  esp_mqtt_client_config_t c = {};
  c.broker.address.hostname = r->host;
  c.broker.address.transport = MQTT_TRANSPORT_OVER_SSL;
  c.broker.address.port = 8883;
  c.broker.verification.crt_bundle_attach = tlsAttachFor(r->slot);
  // The TLS hostname MUST stay set: with it unset (skip_cert_common_name_check) this core's mbedTLS refuses to verify at all
  // (MBEDTLS_ERR_SSL_CERTIFICATE_VERIFICATION_WITHOUT_HOSTNAME; esp_tls.h: "skip_common_name ... disables BOTH hostname matching and SNI").
  // Default: hostname = the printer's address; mbedTLS's own name check against an IP is meaningless for Bambu certificates, so tls_trust.cpp
  // replaces it with a strict "certificate name == this printer's serial" check. PM_TLS_CN_VIA_HOSTNAME 1 lets mbedTLS match the serial itself.
  if (cfg().cnViaHostname) c.broker.verification.common_name = pc.serial;
  c.credentials.username = "bblp";
  c.credentials.client_id = r->clientId;
  c.credentials.authentication.password = pc.code;
  c.session.keepalive = PM_MQTT_KEEPALIVE_S;
  c.network.disable_auto_reconnect = true;                                 // back-off is ours (jitter, bounds, diagnostics)
  c.network.timeout_ms = (int)PM_CONNECT_TIMEOUT_MS;
  c.task.priority = 3;
  c.task.stack_size = 10240;
  c.buffer.size = PM_MQTT_CHUNK_BYTES;
  c.buffer.out_size = 512;
  tlsDiagReset(r->slot);
  r->h = esp_mqtt_client_init(&c);
  if (!r->h) return false;
  esp_mqtt_client_register_event(r->h, MQTT_EVENT_ANY, onMqttEvent, r);
  if (esp_mqtt_client_start(r->h) != ESP_OK) { esp_mqtt_client_destroy(r->h); r->h = nullptr; return false; }
  return true;
}

static uint32_t backoffFor(uint32_t attempt) {
  uint32_t base = PM_BACKOFF_MIN_MS;
  for (uint32_t i = 1; i < attempt && base < PM_BACKOFF_MAX_MS; i++) base *= 2;
  if (base > PM_BACKOFF_MAX_MS) base = PM_BACKOFF_MAX_MS;
  uint32_t jitter = base / 5;                                              // +-20 %
  return base - jitter + (jitter ? esp_random() % (2 * jitter + 1) : 0);
}

static void enterBackoff(Rt *r, uint32_t now) {
  teardown(r);
  if (!netWifiUp()) hubOnFail(r->slot, FailKind::NoWifi, 0, 0);          // the real cause when the radio link is gone
  const uint32_t d = backoffFor(hubAttemptCount(r->slot));
  r->retryAt = now + d;
  r->st = RtState::Backoff; r->stateSince = now;
  hubOnPhase(r->slot, ConnPhase::Backoff);
}

static void sendProbe(Rt *r, bool version, bool pushAll) {
  if (!r->h) return;
  bool okV = true, okP = true;
  if (version) okV = esp_mqtt_client_publish(r->h, r->reqTopic, kReqGetVersion, (int)sizeof(kReqGetVersion) - 1, 0, 0) >= 0;
  if (pushAll) okP = esp_mqtt_client_publish(r->h, r->reqTopic, kReqPushAll, (int)sizeof(kReqPushAll) - 1, 0, 0) >= 0;
  hubProbeSent(r->slot, version && okV, pushAll && okP);
}

static void step(Rt *r) {
  const uint32_t now = nowMs();
  const PrinterCfg &pc = cfg().pr[r->slot];
  switch (r->st) {
    case RtState::Init: {
      if (!pc.valid) { hubOnFail(r->slot, FailKind::BadConfig, 0, 0); setStatus(r, "not configured: %s", pc.problem); r->st = RtState::Dead; break; }
      snprintf(r->topic, sizeof r->topic, "device/%s/report", pc.serial);
      snprintf(r->reqTopic, sizeof r->reqTopic, "device/%s/request", pc.serial);
      snprintf(r->clientId, sizeof r->clientId, "pmon-%06X-%d", (unsigned)(ESP.getEfuseMac() >> 24) & 0xFFFFFF, (int)r->slot);
      if (!allocBuffers(r)) {
        hubOnFail(r->slot, FailKind::LowMemory, 0, 0);
        setStatus(r, "no memory for buffers");
        r->retryAt = now + kAllocRetryMs; r->st = RtState::Backoff; r->stateSince = now;
        break;
      }
      r->st = RtState::WaitNet; r->stateSince = now;
      break;
    }
    case RtState::WaitNet: {
      if (!netWifiUp()) { hubOnPhase(r->slot, ConnPhase::WaitWifi); setStatus(r, "waiting for Wi-Fi"); break; }
      const bool needClock = tlsChecksDates() && pc.tls == TlsMode::CaChain && !cfg().allowUnsyncedClock;
      if (needClock && !netClockValid()) {
        if ((uint32_t)(now - netWifiUpSinceMs()) < (uint32_t)PM_CLOCK_WAIT_MS) { hubOnPhase(r->slot, ConnPhase::WaitClock); setStatus(r, "waiting for network time"); }
        else { hubOnFail(r->slot, FailKind::ClockNotSynced, 0, 0); setStatus(r, "network time unavailable"); enterBackoff(r, now); }
        break;
      }
      if (heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < kMinFreeBlock) {
        hubOnFail(r->slot, FailKind::LowMemory, (int32_t)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT), 0);
        setStatus(r, "largest free block %u B", (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
        enterBackoff(r, now);
        break;
      }
      hubOnPhase(r->slot, ConnPhase::Connecting);
      if (!hubEverConnected(r->slot) && hubAttemptCount(r->slot) == 0 && discoveryWaitFirst(r->slot)) {
        setStatus(r, "looking for the printer on the network");
        break;
      }
      if (!startClient(r)) { hubOnFail(r->slot, FailKind::LowMemory, 0, 0); setStatus(r, "client start failed"); enterBackoff(r, now); break; }
      r->st = RtState::Connecting; r->startedAt = now; r->stateSince = now;
      setStatus(r, "connecting");
      break;
    }
    case RtState::Connecting: {
      RtEvent e;
      while (xQueueReceive(r->q, &e, 0) == pdTRUE) {
        if (e.type == EvType::Connected) { r->st = RtState::Up; r->stateSince = now; setStatus(r, "connected, subscribed"); }
        else if (e.type == EvType::Error || e.type == EvType::Disconnected) { enterBackoff(r, now); return; }
      }
      if (r->st == RtState::Connecting && discoveryTakeKick(r->slot)) {
        char h[sizeof r->host];
        discoveryHostFor(r->slot, h, sizeof h);
        if (strcmp(h, r->host) != 0) {                                    // the printer announced another address: stop waiting on the old one
          setStatus(r, "printer moved to another address, reconnecting");
          teardown(r); r->st = RtState::WaitNet; r->stateSince = now;
          break;
        }
      }
      if (r->st == RtState::Connecting && (uint32_t)(now - r->startedAt) > (uint32_t)PM_CONNECT_TIMEOUT_MS + 4000UL) {
        hubOnFail(r->slot, FailKind::Unreachable, 0, 0);
        setStatus(r, "connect timeout");
        enterBackoff(r, now);
      }
      break;
    }
    case RtState::Up: {
      RtEvent e;
      while (xQueueReceive(r->q, &e, 0) == pdTRUE) {
        if (e.type == EvType::Error || e.type == EvType::Disconnected) { setStatus(r, "connection lost"); enterBackoff(r, now); return; }
      }
      (void)discoveryTakeKick(r->slot);                                   // connected: a re-appearance notice is old news
      if (hubSilentTooLong(r->slot)) {                                    // the session is open, but the printer has stopped reporting on it
        hubOnFail(r->slot, FailKind::NoData, 0, 0);
        setStatus(r, "connected but no reports, starting a new session");
        enterBackoff(r, now);
        return;
      }
      bool wantV = false, wantP = false;
      if (hubProbeDue(r->slot, wantV, wantP)) sendProbe(r, wantV, wantP);
      break;
    }
    case RtState::Backoff:
      // The printer re-appeared (switched on again) or announced a new address: no reason to sit out the back-off.
      if (discoveryTakeKick(r->slot) && r->h == nullptr && r->rx) { setStatus(r, "printer announced itself, retrying now"); r->retryAt = now; }
      if ((int32_t)(now - r->retryAt) >= 0) { r->st = r->rx ? RtState::WaitNet : RtState::Init; r->stateSince = now; }   // no buffers yet: allocate again
      break;
    case RtState::Dead:
      break;
  }
}

static void supervisorTask(void *) {
  while (g_run) {
    for (int i = 0; i < SLOTS; i++) step(&g_rt[i]);
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  for (int i = 0; i < SLOTS; i++) teardown(&g_rt[i]);
  g_sup = nullptr;
  vTaskDelete(nullptr);
}

void clientsStart() {
  if (g_sup) return;
  for (int i = 0; i < SLOTS; i++) {
    g_rt[i].slot = (Slot)i;
    g_rt[i].q = xQueueCreate(8, sizeof(RtEvent));
  }
  g_run = true;
  xTaskCreate(supervisorTask, "pm_sup", 4096, nullptr, 2, &g_sup);
}

void clientsStop() { g_run = false; }

void clientStatusText(Slot s, char *out, size_t n) {
  char tmp[sizeof g_rt[0].status];
  portENTER_CRITICAL(&g_statusMux);
  memcpy(tmp, g_rt[s].status, sizeof tmp);
  portEXIT_CRITICAL(&g_statusMux);
  tmp[sizeof tmp - 1] = 0;
  snprintf(out, n, "%s", tmp);
}
uint32_t clientRxBufferBytes(Slot s) { return (uint32_t)g_rt[s].rxCap; }
bool clientRxInPsram(Slot s) { return g_rt[s].rxPsram; }
void clientRequestCapture(Slot s) { g_rt[s].capture = true; }

}  // namespace pm
