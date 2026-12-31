#include "check.h"
#include "rig.h"

using namespace pm;

void testEvents() {
  SECTION("events: an old Finished report at boot is a baseline, not a completion");
  {
    Rig r; r.connect();
    r.feed(P("\"gcode_state\":\"FINISH\",\"mc_percent\":100,\"subtask_name\":\"Old\"", true));
    r.advance(10000);
    r.feed(P("\"gcode_state\":\"FINISH\",\"mc_percent\":100", true));       // pushall echo
    r.disconnect(); r.advance(5000); r.connect();
    r.feed(P("\"gcode_state\":\"FINISH\",\"mc_percent\":100", true));       // after a reconnect
    r.advance(10000);
    CHECK_EQ((int)r.events.size(), 0);
  }

  SECTION("events: a state that was never seen running is not a completion or a failure");
  {
    Rig r; r.connect();
    r.feed(P("\"gcode_state\":\"IDLE\"", true));
    r.advance(5000);
    r.feed(P("\"gcode_state\":\"FINISH\""));                                 // Idle -> Finish without a job in between
    r.advance(5000);
    r.feed(P("\"gcode_state\":\"FAILED\""));                                // Finish -> Failed
    r.advance(10000);
    CHECK_EQ((int)r.events.size(), 0);
  }

  SECTION("events: verified finish raises exactly one event, not repeated by duplicates, snapshots or reconnects");
  {
    Rig r; r.connect();
    r.feed(P(R"("gcode_state":"RUNNING","mc_percent":99,"subtask_name":"Job A")", true));
    r.advance(5000);
    r.feed(P("\"gcode_state\":\"FINISH\",\"mc_percent\":100"));
    CHECK_EQ(r.count(EventKind::Finished), 1);
    r.feed(P("\"gcode_state\":\"FINISH\""));                                // repeat MQTT message
    r.feed(P("\"gcode_state\":\"FINISH\",\"subtask_name\":\"Job A\"", true));    // pushall
    r.disconnect(); r.advance(3000); r.connect();
    r.feed(P("\"gcode_state\":\"FINISH\",\"subtask_name\":\"Job A\"", true));    // after reconnect
    r.advance(20000);
    CHECK_EQ(r.count(EventKind::Finished), 1);
    CHECK_EQ((int)r.events.size(), 1);
    CHECK(r.events[0].slot == SLOT_A1);
  }

  SECTION("events: the same file printed twice gives two separate completions");
  {
    Rig r; r.connect();
    r.feed(P("\"gcode_state\":\"RUNNING\",\"subtask_name\":\"Same\"", true));
    r.advance(1000);  r.feed(P("\"gcode_state\":\"FINISH\""));
    r.advance(60000); r.feed(P("\"gcode_state\":\"PREPARE\""));
    r.advance(1000);  r.feed(P("\"gcode_state\":\"RUNNING\",\"subtask_name\":\"Same\""));
    r.advance(1000);  r.feed(P("\"gcode_state\":\"FINISH\""));
    CHECK_EQ(r.count(EventKind::Finished), 2);
    CHECK(r.events[0].id != r.events[1].id);
  }

  SECTION("events: a print that finished while we were disconnected is announced once");
  {
    Rig r; r.connect();
    r.feed(P("\"gcode_state\":\"RUNNING\",\"subtask_name\":\"Long job\"", true));
    r.disconnect(); r.advance(600000, 5000);
    r.connect();
    r.feed(P("\"gcode_state\":\"FINISH\",\"subtask_name\":\"Long job\"", true));
    CHECK_EQ(r.count(EventKind::Finished), 1);
    r.feed(P("\"gcode_state\":\"FINISH\"", true));
    CHECK_EQ(r.count(EventKind::Finished), 1);
  }

  SECTION("events: ordinary pauses are silent; unexpected pauses need attention once");
  {
    Rig r; r.connect();
    r.feed(P("\"gcode_state\":\"RUNNING\",\"stg_cur\":0", true));
    r.advance(1000);
    r.feed(P("\"gcode_state\":\"PAUSE\",\"stg_cur\":16"));                 // paused by the user
    r.advance(10000);
    CHECK_EQ((int)r.events.size(), 0);
    r.feed(P("\"gcode_state\":\"RUNNING\",\"stg_cur\":0"));
    r.advance(1000);
    r.feed(P("\"gcode_state\":\"PAUSE\""));                                // state flips first ...
    r.advance(1000);
    r.feed(P("\"stg_cur\":6"));                                            // ... reason (filament ran out) arrives a moment later
    r.advance(5000);
    CHECK_EQ(r.count(EventKind::Attention), 1);
    r.advance(30000);
    CHECK_EQ(r.count(EventKind::Attention), 1);                            // not repeated while paused
    r.feed(P("\"gcode_state\":\"RUNNING\",\"stg_cur\":0"));
    r.advance(1000);
    r.feed(P("\"gcode_state\":\"PAUSE\",\"stg_cur\":6"));                  // runs out again later in the same job
    r.advance(5000);
    CHECK_EQ(r.count(EventKind::Attention), 2);                            // a new occurrence is a new event
  }

  SECTION("events: error codes are announced once per occurrence; a pause with the same error does not double up");
  {
    Rig r; r.connect();
    r.feed(P("\"gcode_state\":\"RUNNING\",\"print_error\":0", true));
    r.advance(1000);
    r.feed(P("\"gcode_state\":\"PAUSE\",\"print_error\":83935249,\"stg_cur\":35"));
    CHECK_EQ(r.count(EventKind::Attention), 1);                            // announced straight away by the error edge
    r.advance(6000);
    CHECK_EQ(r.count(EventKind::Attention), 1);                            // pause classification does not repeat it
    r.feed(P("\"print_error\":83935249"));                                 // same value re-sent: no new event
    CHECK_EQ(r.count(EventKind::Attention), 1);
    CHECK(r.events[0].code == 83935249u);
  }

  SECTION("events: user cancellation is not a failure");
  {
    Rig r; r.connect();
    r.feed(P("\"gcode_state\":\"RUNNING\"", true));
    r.advance(1000);
    r.feed(P("\"gcode_state\":\"FAILED\",\"print_error\":50348044"));
    r.advance(6000);
    CHECK_EQ((int)r.events.size(), 0);
  }
  {
    Rig r; r.connect();                                                     // cancel code arrives a second later
    r.feed(P("\"gcode_state\":\"RUNNING\"", true));
    r.advance(1000);
    r.feed(P("\"gcode_state\":\"FAILED\""));
    r.advance(1000);
    r.feed(P("\"print_error\":50348044"));
    r.advance(6000);
    CHECK_EQ((int)r.events.size(), 0);
  }
  {
    Rig r; r.connect();                                                     // cancel code is reset to 0 before classification
    r.feed(P("\"gcode_state\":\"RUNNING\"", true));
    r.advance(1000);
    r.feed(P("\"print_error\":50348044"));
    r.feed(P("\"gcode_state\":\"FAILED\""));
    r.feed(P("\"print_error\":0"));
    r.advance(6000);
    CHECK_EQ((int)r.events.size(), 0);
  }

  SECTION("events: a real failure is announced once");
  {
    Rig r; r.connect();
    r.feed(P("\"gcode_state\":\"RUNNING\"", true));
    r.advance(1000);
    r.feed(P("\"gcode_state\":\"FAILED\""));                                // no error code at all
    r.advance(6000);
    CHECK_EQ(r.count(EventKind::Failed), 1);
    r.feed(P("\"gcode_state\":\"FAILED\"", true));
    r.advance(10000);
    CHECK_EQ(r.count(EventKind::Failed), 1);
  }
  {
    Rig r; r.connect();                                                     // failure with an error code: one alert, not two
    r.feed(P("\"gcode_state\":\"RUNNING\"", true));
    r.advance(1000);
    r.feed(P("\"gcode_state\":\"FAILED\",\"print_error\":134250507"));
    r.advance(6000);
    CHECK_EQ((int)r.events.size(), 1);
  }

  SECTION("events: connectivity trouble is its own calm notice, once per outage, only for a printer that was reachable");
  {
    Rig r;                                                                  // never reachable since boot (e.g. switched off): no banner noise
    r.st.onFail(FailKind::Unreachable, 0, 0, r.now);
    r.advance(PM_CONN_LOST_NOTICE_MS + 60000, 5000);
    CHECK_EQ((int)r.events.size(), 0);
  }
  {
    Rig r; r.connect(); r.feed(P("\"gcode_state\":\"IDLE\"", true));
    r.advance(5000);
    r.disconnect();
    r.advance(60000);
    CHECK_EQ((int)r.events.size(), 0);                                      // not yet 90 s
    r.advance(40000);
    CHECK_EQ(r.count(EventKind::ConnLost), 1);
    r.advance(300000, 5000);
    CHECK_EQ(r.count(EventKind::ConnLost), 1);                             // not repeated
    r.connect(); r.feed(P("\"gcode_state\":\"IDLE\"", true));
    r.advance(2000);
    r.disconnect();
    r.advance(PM_CONN_LOST_NOTICE_MS + 5000, 5000);
    CHECK_EQ(r.count(EventKind::ConnLost), 2);                             // a second outage is a new notice
    for (auto &e : r.events) CHECK(e.kind == EventKind::ConnLost);          // never disguised as a printer error
    NotifCenter nc; nc.init();
    nc.post(r.events[0], SLOT_P2S);                                         // r is the A1 rig; P2S is on screen
    CHECK(nc.forPage(SLOT_P2S) != nullptr && !nc.dotFor(SLOT_A1));          // banner yes, "something happened" dot no
  }

  SECTION("events: clean boot with the printer already running raises nothing");
  {
    Rig r; r.connect();
    r.feed(P(R"("gcode_state":"RUNNING","mc_percent":55,"subtask_name":"Midway")", true));
    r.advance(30000, 1000);
    r.feed(P("\"mc_percent\":56"));
    CHECK_EQ((int)r.events.size(), 0);
  }

  SECTION("notifications: banner only for the hidden printer; dismiss keeps the page; dot until opened");
  {
    NotifCenter nc; nc.init();
    Event e; e.kind = EventKind::Finished; e.slot = SLOT_A1; e.id = 11;
    nc.post(e, SLOT_A1);                                                    // A1 is on screen: its own page shows it
    CHECK(nc.forPage(SLOT_A1) == nullptr && !nc.dotFor(SLOT_A1));
    nc.post(e, SLOT_P2S);                                                   // P2S is on screen: banner for A1
    const Banner *b = nc.forPage(SLOT_P2S);
    CHECK(b != nullptr && b->slot == SLOT_A1 && b->kind == EventKind::Finished);
    CHECK(nc.dotFor(SLOT_A1));
    CHECK(nc.forPage(SLOT_A1) == nullptr);                                  // never shown on A1's own page
    char txt[48]; NotifCenter::bannerText(*b, "A1", txt, sizeof txt);
    CHECK_STR(txt, "A1 finished printing");
    nc.dismiss(SLOT_A1);
    CHECK(nc.forPage(SLOT_P2S) == nullptr && nc.dotFor(SLOT_A1));          // banner gone, dot stays
    nc.acknowledge(SLOT_A1);                                                // user opened A1
    CHECK(!nc.dotFor(SLOT_A1) && nc.forPage(SLOT_P2S) == nullptr);
    // priority: an attention banner is not replaced by a connectivity notice
    Event att; att.kind = EventKind::Attention; att.slot = SLOT_P2S; att.id = 5;
    Event lost; lost.kind = EventKind::ConnLost; lost.slot = SLOT_P2S; lost.id = 6;
    nc.post(att, SLOT_A1); nc.post(lost, SLOT_A1);
    CHECK(nc.forPage(SLOT_A1) != nullptr && nc.forPage(SLOT_A1)->kind == EventKind::Attention);
    nc.clearKind(SLOT_P2S, EventKind::ConnLost);                            // a different kind: no effect
    CHECK(nc.forPage(SLOT_A1) != nullptr);
    Event lost2; lost2.kind = EventKind::ConnLost; lost2.slot = SLOT_A1; lost2.id = 7;
    nc.post(lost2, SLOT_P2S);
    nc.clearKind(SLOT_A1, EventKind::ConnLost);                             // link recovered
    CHECK(nc.forPage(SLOT_P2S) == nullptr || nc.forPage(SLOT_P2S)->slot != SLOT_A1);
  }
}
