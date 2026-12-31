// Printer announcements (announce.cpp) and the "Turned off" link state built on them.
#include "check.h"
#include "rig.h"
#include "../printer_monitor/announce.h"

using namespace pm;

static const char *RUNNING = "\"gcode_state\":\"RUNNING\",\"stg_cur\":0,\"mc_percent\":10,\"mc_remaining_time\":50,\"nozzle_temper\":220,\"bed_temper\":60,"
                             "\"nozzle_target_temper\":220,\"bed_target_temper\":60,\"subtask_name\":\"bracket\"";

// Same layout as the announcement a P2S sent on 2026-10-31 (UDP 2021); serial, name and addresses are invented.
static const char *NOTIFY =
    "NOTIFY * HTTP/1.1\r\n"
    "Host: 239.255.255.250:1990\r\n"
    "Server: UPnP/1.0\r\n"
    "Location: 192.168.1.77\r\n"
    "NT: urn:bambulab-com:device:3dprinter:1\r\n"
    "NTS: ssdp:alive\r\n"
    "USN: 22E8BJ5A1200195\r\n"
    "Cache-Control: max-age=1800\r\n"
    "DevModel.bambu.com: N7\r\n"
    "DevName.bambu.com: My printer\r\n"
    "DevConnect.bambu.com: cloud\r\n"
    "DevBind.bambu.com: occupied\r\n"
    "Devseclink.bambu.com: secure\r\n"
    "DevInf.bambu.com: wlan0\r\n"
    "DevVersion.bambu.com: 01.03.00.00\r\n"
    "DevCap.bambu.com: 1\r\n\r\n";

static bool parse(const std::string &s, Announce &a, const char *src = "192.168.1.200") { return parseAnnounce(s.data(), s.size(), src, a); }
static std::string replaced(std::string s, const std::string &from, const std::string &to) {
  size_t p = s.find(from);
  if (p != std::string::npos) s.replace(p, from.size(), to);
  return s;
}

void testAnnounce() {
  SECTION("announce: a printer's NOTIFY gives serial, address, model and mode");
  {
    Announce a;
    CHECK(parse(NOTIFY, a));
    CHECK_STR(a.serial, "22E8BJ5A1200195");
    CHECK_STR(a.ip, "192.168.1.77");                            // Location wins over the sender address
    CHECK_STR(a.model, "N7");
    CHECK_STR(a.connect, "cloud");
  }
  SECTION("announce: address variants");
  {
    Announce a;
    CHECK(parse(replaced(NOTIFY, "Location: 192.168.1.77\r\n", ""), a) && std::string(a.ip) == "192.168.1.200");      // no Location: sender
    CHECK(parse(replaced(NOTIFY, "192.168.1.77", "http://192.168.1.9:80/desc.xml"), a) && std::string(a.ip) == "192.168.1.9");
    CHECK(parse(replaced(NOTIFY, "192.168.1.77", "printer.local"), a) && std::string(a.ip) == "192.168.1.200");     // host name: sender
    CHECK(parse(replaced(NOTIFY, "192.168.1.77", "192.168.1.300"), a) && std::string(a.ip) == "192.168.1.200");     // not an address
    CHECK(parse(replaced(NOTIFY, "Location: 192.168.1.77\r\n", ""), a, "junk") && a.ip[0] == 0);                    // nothing usable
    CHECK(parse(replaced(NOTIFY, "192.168.1.77", std::string(300, '9')), a) && std::string(a.ip) == "192.168.1.200"); // oversize value
    std::string lf = NOTIFY; for (size_t p; (p = lf.find("\r\n")) != std::string::npos;) lf.replace(p, 2, "\n");
    CHECK(parse(lf, a) && std::string(a.serial) == "22E8BJ5A1200195" && std::string(a.ip) == "192.168.1.77");       // bare \n line ends
    std::string lower = replaced(replaced(NOTIFY, "USN:", "usn:"), "Location:", "LOCATION:");
    CHECK(parse(lower, a) && std::string(a.serial) == "22E8BJ5A1200195" && std::string(a.ip) == "192.168.1.77");
    CHECK(parse(replaced(NOTIFY, "NOTIFY * HTTP/1.1", "HTTP/1.1 200 OK"), a));                                      // reply to a search
  }
  SECTION("announce: other traffic is not a printer");
  {
    Announce a;
    const char *router = "NOTIFY * HTTP/1.1\r\nHost: 239.255.255.250:1900\r\nLocation: http://192.168.1.1:5000/rootDesc.xml\r\n"
                         "NT: upnp:rootdevice\r\nNTS: ssdp:alive\r\nUSN: uuid:2f402f80-da50-11e1-9b23-001788255acc::upnp:rootdevice\r\n\r\n";
    CHECK(!parse(router, a));
    CHECK(!parse(replaced(NOTIFY, "NOTIFY * HTTP/1.1", "M-SEARCH * HTTP/1.1"), a));                                 // a search, not an announcement
    CHECK(!parse(replaced(NOTIFY, "ssdp:alive", "ssdp:byebye"), a));                                               // going away is no sign of life
    CHECK(!parse(replaced(NOTIFY, "USN: 22E8BJ5A1200195", "USN: 22E8 BJ5A"), a));
    CHECK(!parse(replaced(NOTIFY, "USN: 22E8BJ5A1200195", "USN: 22E"), a));
    CHECK(!parse(replaced(NOTIFY, "USN: 22E8BJ5A1200195\r\n", ""), a));
    CHECK(!parse(std::string(NOTIFY).substr(0, 9), a));                                                            // truncated
    CHECK(!parseAnnounce(nullptr, 0, nullptr, a));
    CHECK(!parse("", a));
    std::string bin(600, '\0'); CHECK(!parse(bin, a));
  }
}

void testPresence() {
  SECTION("presence: without the announcement listener nothing is ever called \"Turned off\"");
  {
    Rig r;
    r.st.onFail(FailKind::Unreachable, 0, 0, r.now);
    r.advance(600000, 5000);
    CHECK(r.view().link == Link::Unreachable);
    CHECK(!r.st.seemsOff(r.now) && !r.view().heardRecently);
  }
  SECTION("presence: unreachable and never announced -> Turned off, but only after the silence limit");
  {
    Rig r;
    r.st.onListening(r.now);
    r.st.onFail(FailKind::Unreachable, 0, 0, r.now);
    r.advance(PM_PRESENCE_LOST_MS - 1000, 1000);
    CHECK(r.view().link == Link::Unreachable);
    r.advance(2000, 1000);
    PrinterView v = r.view();
    CHECK(v.link == Link::PoweredOff);
    CHECK_STR(linkChip(v.link), "Turned off");
    CHECK(!v.hasData && !v.dim);
    CHECK(v.silentMs > PM_PRESENCE_LOST_MS);
    r.st.onPhase(ConnPhase::Connecting, r.now);                  // the next retry does not flip it back to "Connecting"
    CHECK(r.view().link == Link::PoweredOff);
  }
  SECTION("presence: a printer that announces itself is ON, even when the connection fails");
  {
    Rig r;
    r.st.onListening(r.now);
    for (int i = 0; i < 24; i++) {                               // 2 minutes of announcements every 5 s, connection failing
      r.st.onHeard(r.now);
      if (i % 4 == 0) r.st.onFail(FailKind::Unreachable, 0, 0, r.now);
      r.advance(5000, 1000);
    }
    PrinterView v = r.view();
    CHECK(v.link == Link::Unreachable);
    CHECK(v.heardRecently);
    r.st.onPhase(ConnPhase::Connecting, r.now);                  // retrying keeps the reason on screen (no flicker)
    CHECK(r.view().link == Link::Unreachable);
  }
  SECTION("presence: a printing printer that is switched off shows Turned off, not its old job");
  {
    Rig r;
    r.st.onListening(r.now);
    r.connect();
    for (int i = 0; i < 6; i++) { r.st.onHeard(r.now); r.feed(P(RUNNING, i == 0)); r.advance(5000, 1000); }
    r.st.onHeard(r.now); r.feed(P(RUNNING));
    CHECK(r.view().link == Link::Live);
    r.advance(PM_STALE_ACTIVE_MS + 2000, 1000);                  // switched off: no reports, no announcements; MQTT session not timed out yet
    PrinterView v = r.view();
    CHECK(v.link == Link::PoweredOff);
    CHECK(!v.hasData && v.hadData);
    CHECK(!v.jobKnown && !v.percentKnown && !v.etaKnown && !v.nozzle.known && !v.bed.known);
    r.disconnect();                                              // the session times out later
    CHECK(r.view().link == Link::PoweredOff);
    r.st.onFail(FailKind::Unreachable, 0, 0, r.now);
    CHECK(r.view().link == Link::PoweredOff);
    r.advance(PM_CONN_LOST_NOTICE_MS, 1000);
    CHECK(r.count(EventKind::ConnLost) == 1);                    // one calm notice, worded "turned off"
    Banner b; b.kind = EventKind::ConnLost; b.code = r.events.back().code;
    char t[48]; NotifCenter::bannerText(b, "A1", t, sizeof t);
    CHECK_STR(t, "A1 turned off");
    // ... and switched on again: it announces itself, then connects
    r.st.onHeard(r.now);
    CHECK(r.view().link == Link::Unreachable);                   // on, not connected yet
    r.advance(5000, 1000); r.st.onHeard(r.now);
    r.connect();
    r.feed(P(RUNNING, true));
    CHECK(r.view().link == Link::Live);
  }
  SECTION("presence: problems on the monitor's side keep their own name");
  {
    struct { FailKind k; Link l; } t[] = { {FailKind::NoWifi, Link::WifiDown}, {FailKind::LowMemory, Link::LowMemory},
                                           {FailKind::BadConfig, Link::BadConfig}, {FailKind::ClockNotSynced, Link::ClockNotSynced} };
    for (auto &c : t) {
      Rig r; r.st.onListening(r.now); r.st.onFail(c.k, 0, 0, r.now);
      r.advance(PM_PRESENCE_LOST_MS * 3, 5000);
      CHECK(r.view().link == c.l);
    }
    Rig w; w.st.onListening(w.now); w.advance(PM_PRESENCE_LOST_MS * 3, 5000);
    w.st.onPhase(ConnPhase::WaitWifi, w.now);
    CHECK(w.view().link == Link::WifiDown);
  }
  SECTION("presence: a printer that announces rarely gets a longer silence limit");
  {
    Rig r;
    r.st.onListening(r.now);
    r.st.onHeard(r.now); r.advance(20000, 5000); r.st.onHeard(r.now);       // 20 s between announcements
    r.st.onFail(FailKind::Unreachable, 0, 0, r.now);
    r.advance(60000, 5000);
    CHECK(r.view().link == Link::Unreachable);                   // 60 s < 4 x 20 s
    r.advance(25000, 5000);
    CHECK(r.view().link == Link::PoweredOff);
    r.st.onHeard(r.now); r.st.onHeard(r.now + 100);              // the same announcement on both ports is not a new gap
    CHECK(r.st.conn.heardGapMs > 1000);
  }
  SECTION("presence: a live connection is never overruled by missing announcements");
  {
    Rig r;
    r.st.onListening(r.now);
    r.connect();
    for (int i = 0; i < 40; i++) { r.feed(P(RUNNING, i == 0)); r.advance(3000, 1000); }   // 2 minutes of data, no announcements at all
    CHECK(r.view().link == Link::Live);
  }
  SECTION("presence: explicit offline still wins; a restarted listener starts counting again");
  {
    Rig r;
    r.st.onListening(r.now);
    r.connect(); r.feed(P(RUNNING, true));
    r.feed("{\"event\":{\"event\":\"client.disconnected\"}}");
    r.advance(PM_PRESENCE_LOST_MS * 2, 5000);
    CHECK(r.view().link == Link::Offline);
    Rig q;
    q.st.onListening(q.now);
    q.st.onFail(FailKind::Unreachable, 0, 0, q.now);
    q.advance(PM_PRESENCE_LOST_MS + 5000, 5000);
    CHECK(q.view().link == Link::PoweredOff);
    q.st.onListening(q.now);                                     // Wi-Fi came back: the listener starts over
    CHECK(q.view().link == Link::Unreachable);
  }
}
