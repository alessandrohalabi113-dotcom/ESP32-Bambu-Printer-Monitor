#include "check.h"
#include "rig.h"
#include "../printer_monitor/gesture.h"
#include "../printer_monitor/msg_assembler.h"
#include "../printer_monitor/pm_format.h"
#include "../printer_monitor/pm_config.h"
#include "../printer_monitor/conn_classify.h"
#include <errno.h>

using namespace pm;

void testConfig() {
  SECTION("config: placeholders / empty settings are reported, never silently accepted");
  const MonitorCfg &c = cfg();                      // host build: no monitor_config.h -> all defaults
  CHECK(!c.haveUserFile);
  CHECK(!c.wifiValid);
  CHECK(!c.pr[0].valid && !c.pr[1].valid);
  CHECK_STR(c.pr[0].problem, "host: empty (printer IP address)");
  CHECK(c.pr[0].model == Model::P2S && c.pr[1].model == Model::A1);
  CHECK(c.pr[0].slot == SLOT_P2S && c.pr[1].slot == SLOT_A1);
  CHECK(!c.demo && !c.diag && !c.insecureTls && !c.allowUnsyncedClock);       // risky options are OFF by default

  SECTION("config: validation rules");
  PrinterCfg p;
  fillPrinter(p, SLOT_P2S, Model::P2S, "P2S", "192.168.1.50", "22e8bj5a1200195", "12345678", "", false);
  CHECK(p.valid); CHECK_STR(p.serial, "22E8BJ5A1200195"); CHECK(p.tls == TlsMode::CaChain && !p.hasPin); CHECK(p.warning[0] == 0);
  fillPrinter(p, SLOT_A1, Model::A1, "", "printer.local", "22E8BJ5A1200195", "abcd1234", "", false);
  CHECK(p.valid); CHECK_STR(p.name, "A1");               // empty name falls back to the model
  CHECK(p.warning[0] != 0);                              // a P2S-looking serial on an A1 page: soft warning, not an error
  fillPrinter(p, SLOT_A1, Model::A1, "A1", "192.168.1.51", "22E8BJ5A120019", "12345678", "", false); CHECK(!p.valid);   // 14 chars
  fillPrinter(p, SLOT_A1, Model::A1, "A1", "192.168.1.51", "22E8BJ5A12001-5", "12345678", "", false); CHECK(!p.valid);
  fillPrinter(p, SLOT_A1, Model::A1, "A1", "192.168.1.51", "039C0AA12345678", "12\"4", "", false); CHECK(!p.valid);
  fillPrinter(p, SLOT_A1, Model::A1, "A1", "192.168.1.51", "039C0AA12345678", "123", "", false); CHECK(!p.valid);
  fillPrinter(p, SLOT_A1, Model::A1, "A1", "bad host", "039C0AA12345678", "12345678", "", false); CHECK(!p.valid);
  fillPrinter(p, SLOT_A1, Model::A1, "A1", "0.0.0.0", "039C0AA12345678", "12345678", "", false); CHECK(!p.valid);
  fillPrinter(p, SLOT_A1, Model::A1, "A1", "", "039C0AA12345678", "12345678", "", false); CHECK(!p.valid);

  SECTION("config: certificate pin and diagnostic modes");
  const char *fp = "AA:BB:CC:DD:EE:FF:00:11:22:33:44:55:66:77:88:99:aa:bb:cc:dd:ee:ff:00:11:22:33:44:55:66:77:88:99";
  fillPrinter(p, SLOT_A1, Model::A1, "A1", "192.168.1.51", "039C0AA12345678", "12345678", fp, false);
  CHECK(p.valid && p.hasPin && p.tls == TlsMode::Pin && p.pin[0] == 0xAA && p.pin[31] == 0x99);
  fillPrinter(p, SLOT_A1, Model::A1, "A1", "192.168.1.51", "039C0AA12345678", "12345678", "AABB", false); CHECK(!p.valid);       // wrong length
  fillPrinter(p, SLOT_A1, Model::A1, "A1", "192.168.1.51", "039C0AA12345678", "12345678", "zz", false); CHECK(!p.valid);
  fillPrinter(p, SLOT_A1, Model::A1, "A1", "192.168.1.51", "039C0AA12345678", "12345678", "", true);
  CHECK(p.valid && p.tls == TlsMode::InsecureDiag);                      // only via the explicit diagnostic switch
  uint8_t h[32]; CHECK(!parseSha256Hex("", h)); CHECK(!parseSha256Hex(nullptr, h));

  SECTION("config: the two printers must differ");
  MonitorCfg m;
  fillPrinter(m.pr[0], SLOT_P2S, Model::P2S, "P2S", "192.168.1.50", "22E8BJ5A1200195", "12345678", "", false);
  fillPrinter(m.pr[1], SLOT_A1, Model::A1, "A1", "192.168.1.51", "22E8BJ5A1200195", "87654321", "", false);
  crossCheck(m); CHECK(m.pr[0].valid && !m.pr[1].valid);
  fillPrinter(m.pr[1], SLOT_A1, Model::A1, "A1", "192.168.1.50", "039C0AA12345678", "87654321", "", false);
  crossCheck(m); CHECK(!m.pr[1].valid);
  fillPrinter(m.pr[1], SLOT_A1, Model::A1, "A1", "192.168.1.51", "039C0AA12345678", "87654321", "", false);
  crossCheck(m); CHECK(m.pr[0].valid && m.pr[1].valid);
}

void testClassify() {
  SECTION("connection errors are told apart (DNS / TCP timeout / refused / TLS / credentials / protocol)");
  auto k = [](ErrSource s, int32_t tls, int32_t stack, uint32_t flags, int32_t rc, int32_t err) {
    RawConnError e; e.source = s; e.espTlsErr = tls; e.tlsStackErr = stack; e.verifyFlags = flags; e.connectRc = rc; e.sockErrno = err;
    return classifyConnError(e);
  };
  CHECK(k(ErrSource::ConnectRefused, 0, 0, 0, 4, 0) == FailKind::AuthRejected);
  CHECK(k(ErrSource::ConnectRefused, 0, 0, 0, 5, 0) == FailKind::AuthRejected);
  CHECK(k(ErrSource::ConnectRefused, 0, 0, 0, 3, 0) == FailKind::BrokerRefused);
  CHECK(k(ErrSource::ConnectRefused, 0, 0, 0, 1, 0) == FailKind::BrokerRefused);
  CHECK(k(ErrSource::SubscribeFailed, 0, 0, 0, 0, 0) == FailKind::BrokerRefused);
  CHECK(k(ErrSource::Transport, 0x8001, 0, 0, 0, 0) == FailKind::Dns);
  CHECK(k(ErrSource::Transport, 0x8004, 0, 0, 0, ECONNREFUSED) == FailKind::PortClosed);
  CHECK(k(ErrSource::Transport, 0x8004, 0, 0, 0, ETIMEDOUT) == FailKind::Unreachable);
  CHECK(k(ErrSource::Transport, 0x8004, 0, 0, 0, EHOSTUNREACH) == FailKind::Unreachable);
  CHECK(k(ErrSource::Transport, 0x8006, 0, 0, 0, 0) == FailKind::Unreachable);
  CHECK(k(ErrSource::Transport, 0x801A, -0x2700, 0x08, 0, 0) == FailKind::TlsVerify);
  CHECK(k(ErrSource::Transport, 0x801A, -0x2700, 0, 0, 0) == FailKind::TlsVerify);
  CHECK(k(ErrSource::Transport, 0x801A, -0x7280, 0, 0, 0) == FailKind::TlsHandshake);
  CHECK(k(ErrSource::Transport, 0x8009, 0, 0, 0, 0) == FailKind::TlsHandshake);
  CHECK(k(ErrSource::Transport, 0x801A, -0x7F00, 0, 0, 0) == FailKind::LowMemory);
  CHECK(k(ErrSource::Transport, 0x8017, 0x7F00, 0, 0, 0) == FailKind::LowMemory);      // measured on the board: ssl_setup out of memory, code arrives positive
  CHECK(k(ErrSource::Transport, 0x8017, 0, 0, 0, 0) == FailKind::LowMemory);
  CHECK(k(ErrSource::Transport, 0x801A, 0x2700, 0, 0, 0) == FailKind::TlsVerify);        // positive magnitude is normalised
  CHECK(k(ErrSource::Transport, 0x8002, 0, 0, 0, 0) == FailKind::LowMemory);
  CHECK(k(ErrSource::Transport, 0, 0, 0, 0, 0) == FailKind::Unreachable);
  CHECK(k(ErrSource::None, 0, 0, 0, 0, 0) == FailKind::Other);
  for (int i = 0; i <= (int)FailKind::Other; i++) { CHECK(failKindName((FailKind)i)[0] != 0); CHECK(failKindAdvice((FailKind)i) != nullptr); }
}

static GestureResult press(GestureDetector &g, int x, int y, uint32_t t) { return g.feed(true, (int16_t)x, (int16_t)y, t); }
static GestureResult lift(GestureDetector &g, uint32_t t) { return g.feed(false, 0, 0, t); }

void testGesture() {
  SECTION("gesture: tap");
  {
    GestureDetector g;
    CHECK(press(g, 100, 100, 0).pressEdge);
    press(g, 102, 101, 20);
    GestureResult r = lift(g, 80);
    CHECK(r.kind == GestureKind::Tap && r.released && r.x == 102 && r.y == 101);
    CHECK(lift(g, 100).kind == GestureKind::None);               // repeated "up" samples do nothing
  }
  SECTION("gesture: swipes left and right, one action per press");
  {
    GestureDetector g;
    press(g, 200, 160, 0);
    for (int i = 1; i <= 10; i++) { GestureResult m = press(g, 200 - i * 9, 162, i * 20); CHECK(m.kind == GestureKind::None); }
    CHECK(g.moved());
    GestureResult r = lift(g, 260);
    CHECK(r.kind == GestureKind::SwipeLeft);
    CHECK(lift(g, 280).kind == GestureKind::None);
    press(g, 40, 160, 400);
    for (int i = 1; i <= 8; i++) press(g, 40 + i * 12, 158, 400 + i * 20);
    CHECK(lift(g, 600).kind == GestureKind::SwipeRight);
  }
  SECTION("gesture: drags that are not swipes do nothing (and are not taps)");
  {
    GestureDetector g;
    press(g, 120, 100, 0); for (int i = 1; i <= 10; i++) press(g, 122, 100 + i * 15, i * 20);   // vertical scroll
    CHECK(g.moved());
    CHECK(lift(g, 300).kind == GestureKind::None);
    press(g, 100, 100, 0); press(g, 160, 175, 100);                                           // diagonal
    CHECK(lift(g, 120).kind == GestureKind::None);
    press(g, 200, 100, 0); press(g, 120, 100, 900);                                           // too slow
    CHECK(lift(g, 950).kind == GestureKind::None);
    press(g, 100, 100, 0); press(g, 120, 100, 50);                                            // too short (20 px)
    CHECK(lift(g, 80).kind == GestureKind::None);
  }
  SECTION("gesture: jitter inside the tap slop is still a tap; swipes can be disabled (Details page)");
  {
    GestureDetector g;
    press(g, 100, 100, 0); press(g, 108, 94, 30); press(g, 99, 105, 60);
    CHECK(!g.moved());
    CHECK(lift(g, 90).kind == GestureKind::Tap);
    g.setSwipeEnabled(false);
    press(g, 200, 100, 0); for (int i = 1; i <= 10; i++) press(g, 200 - i * 10, 100, i * 20);
    CHECK(lift(g, 250).kind == GestureKind::None);
  }
  SECTION("gesture: a touch that only wakes a dimmed screen is swallowed");
  {
    GestureDetector g;
    GestureResult e = press(g, 100, 100, 0);
    if (e.pressEdge) g.swallowCurrent();
    CHECK(lift(g, 50).kind == GestureKind::None);
    press(g, 100, 100, 1000);
    CHECK(lift(g, 1050).kind == GestureKind::Tap);               // the next press works normally
  }
}

void testAssembler() {
  SECTION("assembler: whole message, fragments, wrong topic, oversize, out-of-order");
  char buf[1025]; Counters c;
  MsgAssembler a; a.init(buf, 1024, "device/ABC123/report", &c);
  const char *T = "device/ABC123/report";
  std::string msg(900, 'x'); msg[0] = '{'; msg[899] = '}';
  CHECK(a.feed(T, strlen(T), msg.data(), 900, 0, 900) == AsmStatus::Complete);
  CHECK(a.length() == 900 && a.data()[899] == '}' && a.data()[900] == 0);

  // fragmented: 3 chunks, topic only on the first
  CHECK(a.feed(T, strlen(T), msg.data(), 300, 0, 900) == AsmStatus::Partial);
  CHECK(a.feed(nullptr, 0, msg.data() + 300, 300, 300, 900) == AsmStatus::Partial);
  CHECK(a.feed(nullptr, 0, msg.data() + 600, 300, 600, 900) == AsmStatus::Complete);
  CHECK(a.length() == 900 && memcmp(a.data(), msg.data(), 900) == 0);

  // another printer's topic: dropped completely, including its continuation chunks
  const char *O = "device/ZZZ999/report";
  CHECK(a.feed(O, strlen(O), msg.data(), 300, 0, 900) == AsmStatus::DroppedTopic);
  CHECK(a.feed(nullptr, 0, msg.data() + 300, 300, 300, 900) == AsmStatus::Ignored);
  CHECK(a.feed(nullptr, 0, msg.data() + 600, 300, 600, 900) == AsmStatus::Ignored);
  CHECK(c.rxTopicReject == 1);
  CHECK(a.feed(T, strlen(T), msg.data(), 900, 0, 900) == AsmStatus::Complete);        // recovered
  CHECK(a.feed("device/ABC123/repor", 19, msg.data(), 10, 0, 10) == AsmStatus::DroppedTopic);   // prefix is not a match
  CHECK(a.feed("device/ABC123/reportX", 21, msg.data(), 10, 0, 10) == AsmStatus::DroppedTopic);
  CHECK(a.feed(nullptr, 0, msg.data(), 10, 0, 10) == AsmStatus::DroppedTopic);        // no topic on a first chunk

  // oversize: 5000 bytes in 4 chunks of 1250
  std::string big(5000, 'y');
  CHECK(a.feed(T, strlen(T), big.data(), 1250, 0, 5000) == AsmStatus::DroppedOversize);
  CHECK(a.feed(nullptr, 0, big.data(), 1250, 1250, 5000) == AsmStatus::Ignored);
  CHECK(a.feed(nullptr, 0, big.data(), 1250, 2500, 5000) == AsmStatus::Ignored);
  CHECK(a.feed(nullptr, 0, big.data(), 1250, 3750, 5000) == AsmStatus::Ignored);
  CHECK(c.rxOversize == 1 && c.maxMsgBytes == 5000);
  CHECK(a.feed(T, strlen(T), msg.data(), 900, 0, 900) == AsmStatus::Complete);        // next message is fine

  // out-of-order / missing chunk
  CHECK(a.feed(T, strlen(T), msg.data(), 300, 0, 900) == AsmStatus::Partial);
  CHECK(a.feed(nullptr, 0, msg.data() + 600, 300, 600, 900) == AsmStatus::DroppedFrag);   // skipped 300..599
  CHECK(c.rxFragErr >= 1);
  CHECK(a.feed(T, strlen(T), msg.data(), 900, 0, 900) == AsmStatus::Complete);
  // continuation without a start
  CHECK(a.feed(nullptr, 0, msg.data(), 100, 100, 900) == AsmStatus::DroppedFrag);
  // a new message starting before the old one finished
  CHECK(a.feed(T, strlen(T), msg.data(), 300, 0, 900) == AsmStatus::Partial);
  CHECK(a.feed(T, strlen(T), msg.data(), 900, 0, 900) == AsmStatus::Complete);
  CHECK(a.length() == 900);
  // exactly at the cap
  std::string cap(1024, 'z');
  CHECK(a.feed(T, strlen(T), cap.data(), 1024, 0, 1024) == AsmStatus::Complete);
  CHECK(a.feed(T, strlen(T), cap.data(), 1024, 0, 1025) == AsmStatus::DroppedOversize);
}

void testFormat() {
  char b[32];
  SECTION("format: remaining time");
  fmtRemaining(0, b, sizeof b); CHECK_STR(b, "<1 min");
  fmtRemaining(1, b, sizeof b); CHECK_STR(b, "1 min");
  fmtRemaining(8, b, sizeof b); CHECK_STR(b, "8 min");
  fmtRemaining(59, b, sizeof b); CHECK_STR(b, "59 min");
  fmtRemaining(60, b, sizeof b); CHECK_STR(b, "1h 0m");
  fmtRemaining(72, b, sizeof b); CHECK_STR(b, "1h 12m");
  fmtRemaining(1439, b, sizeof b); CHECK_STR(b, "23h 59m");
  fmtRemaining(1500, b, sizeof b); CHECK_STR(b, "1d 1h");

  SECTION("format: data age");
  fmtAge(4000, b, sizeof b); CHECK_STR(b, "4 s");
  fmtAge(59999, b, sizeof b); CHECK_STR(b, "59 s");
  fmtAge(60000, b, sizeof b); CHECK_STR(b, "1 min");
  fmtAge(3 * 3600000UL + 5 * 60000UL, b, sizeof b); CHECK_STR(b, "3h 05m");

  SECTION("format: clock and finish time (test zone UTC+4; other zones in test_timezone.cpp)");
  fmtClockHM(1792411200, b, sizeof b); CHECK_STR(b, "16:00");
  fmtClockHM(1792411200 + 86400 - 12 * 3600 + 2 * 3600, b, sizeof b); CHECK_STR(b, "06:00");   // wraps past midnight correctly
  fmtEta(1792411200 + 72 * 60, 1792411200, b, sizeof b); CHECK_STR(b, "17:12");
  fmtEta(1792445400, 1792411200, b, sizeof b); CHECK_STR(b, "Tomorrow 01:30");              // 21:30 UTC = 01:30 the next day
  fmtEta(1792540800, 1792411200, b, sizeof b); CHECK_STR(b, "Wed 04:00");
  CHECK_EQ(weekdayLocal(1792411200), 1);                                                      // Monday

  SECTION("format: stage names");
  CHECK_STR(stageText(0), "Printing"); CHECK_STR(stageText(2), "Heating bed"); CHECK_STR(stageText(77), "Preparing AMS");
  CHECK(stageText(78) == nullptr && stageText(-1) == nullptr && stageText(255) == nullptr);
  CHECK(stageIsIdleLike(-1) && stageIsIdleLike(255) && !stageIsIdleLike(0));
  CHECK(stageIsAttentionPause(6) && stageIsAttentionPause(35) && !stageIsAttentionPause(16) && !stageIsAttentionPause(5));
  for (int i = 0; i <= 77; i++) CHECK(stageText(i) != nullptr);

  SECTION("format: masking of identifiers for logs and diagnostics");
  maskSerial("22E8BJ5A1200195", b, sizeof b); CHECK_STR(b, "22E...0195");
  maskSerial("", b, sizeof b); CHECK_STR(b, "(none)");
  maskSerial("SHORT", b, sizeof b); CHECK_STR(b, "***");
  maskIp("192.168.1.55", b, sizeof b); CHECK_STR(b, "192.168.x.x");
  maskIp("printer.local", b, sizeof b); CHECK_STR(b, "(hostname)");
  maskSsid("HomeWiFi", b, sizeof b); CHECK_STR(b, "H*******");
  HmsItem h; h.attr = 50331904; h.code = 65543; fmtHms(h, b, sizeof b); CHECK_STR(b, "0300_0100_0001_0007");

  SECTION("format: is a printer's address inside the monitor's own network?");
  CHECK_EQ(sameSubnet("192.168.1.77", "192.168.1.23", "255.255.255.0"), 1);
  CHECK_EQ(sameSubnet("192.168.0.101", "192.168.1.23", "255.255.255.0"), 0);          // the typical wrong-network case
  CHECK_EQ(sameSubnet("192.168.0.101", "192.168.1.23", "255.255.254.0"), 1);          // a /23 network spans both
  CHECK_EQ(sameSubnet("10.0.0.5", "192.168.1.23", "255.255.255.0"), 0);
  CHECK_EQ(sameSubnet("printer.local", "192.168.1.23", "255.255.255.0"), -1);         // host names cannot be compared
  CHECK_EQ(sameSubnet("192.168.1.300", "192.168.1.23", "255.255.255.0"), -1);
  CHECK_EQ(sameSubnet("", "192.168.1.23", "255.255.255.0"), -1);
  CHECK_EQ(sameSubnet("192.168.1.5", "192.168.1.23", ""), -1);                       // link down: no mask known

  SECTION("format: TLS verification flags");
  char tb[96];
  tlsFlagsText(0x08, tb, sizeof tb); CHECK_STR(tb, "issuer not trusted");
  tlsFlagsText(0x08 | 0x200, tb, sizeof tb); CHECK_STR(tb, "issuer not trusted, expired or not yet valid (clock?)");
  tlsFlagsText(0x04, tb, sizeof tb); CHECK_STR(tb, "name mismatch");
  tlsFlagsText(0, tb, sizeof tb); CHECK_STR(tb, "ok");
  tlsFlagsText(0x08 | 0x04 | 0x201, tb, 20); CHECK(strlen(tb) < 20);          // a small buffer is truncated, never overrun

  SECTION("types: Str is UTF-8 safe and sanitises control characters");
  Str<8> s; s.set("ab\tcd\xC3\xA9xyz");      // 'é' is 2 bytes; capacity 7 chars
  CHECK_STR(s.s, "ab cd\xC3\xA9");
  s.set("\xE6\x89\x93\xE6\x89\x93\xE6\x89\x93");   // 3 x 3-byte characters, cap 7 -> 2 characters
  CHECK(strlen(s.s) == 6);
}
