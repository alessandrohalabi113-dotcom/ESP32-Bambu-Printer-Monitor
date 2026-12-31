// Situations the monitor has to get out of by itself: spools that were taken out, sessions that went silent, odd names.
#include "check.h"
#include "rig.h"
#include "../printer_monitor/conn_classify.h"
#include "../printer_monitor/job_title.h"

using namespace pm;

static_assert(PM_SILENT_RECONNECT_MS > 2 * PM_PROBE_PERIOD_MS, "a quiet printer must get two chances to answer before the session is dropped");

void testRecovery() {
  SECTION("recovery: a spool taken out of the AMS disappears with the next full report");
  {
    Rig r; r.connect();
    r.feedFixture("a1_snapshot_running.synthetic.json");
    CHECK_EQ((int)r.view().trayCount, 3);
    // the printer lists an empty slot as a bare id, without any other field
    r.feed(P("\"gcode_state\":\"RUNNING\",\"ams\":{\"tray_now\":\"1\",\"ams\":[{\"id\":\"0\",\"humidity\":\"4\",\"tray\":["
             "{\"id\":\"0\"},{\"id\":\"1\",\"tray_type\":\"PETG\",\"tray_color\":\"1A73E8FF\"},{\"id\":\"2\",\"tray_type\":\"PLA\"},{\"id\":\"3\"}]}]}", true));
    PrinterView v = r.view();
    CHECK_EQ((int)v.trayCount, 2);
    CHECK_EQ((int)v.trays[0].idx, 1);
    CHECK_STR(v.trays[0].type, "PETG");
    CHECK(v.trays[0].active);
    // a delta that merely mentions a slot changes nothing
    r.feed(P("\"mc_percent\":43,\"ams\":{\"ams\":[{\"id\":\"0\",\"tray\":[{\"id\":\"1\"}]}]}"));
    v = r.view();
    CHECK_EQ((int)v.trayCount, 2);
    CHECK_STR(v.trays[0].type, "PETG");
  }

  SECTION("recovery: a paused print keeps its time left but promises no finish time");
  {
    Rig r; r.connect();
    r.feed(P("\"gcode_state\":\"RUNNING\",\"mc_percent\":71,\"mc_remaining_time\":46", true));
    CHECK(r.view().remainKnown && r.view().etaKnown);
    r.feed(P("\"gcode_state\":\"PAUSE\",\"stg_cur\":6"));                // filament ran out
    CHECK(r.view().remainKnown && !r.view().etaKnown);
    r.feed(P("\"gcode_state\":\"RUNNING\",\"stg_cur\":0,\"mc_remaining_time\":46"));
    CHECK(r.view().remainKnown && r.view().etaKnown);
  }

  SECTION("recovery: a session that is open but silent is noticed");
  {
    Rig r;
    r.advance(PM_SILENT_RECONNECT_MS + 1000, 5000);
    CHECK(!r.st.silentTooLong(r.now));                         // not connected: the back-off is in charge
    r.connect();
    CHECK(!r.st.silentTooLong(r.now));
    r.advance(PM_SILENT_RECONNECT_MS - 1000, 5000);
    CHECK(!r.st.silentTooLong(r.now));
    r.advance(2000);
    CHECK(r.st.silentTooLong(r.now));                          // connected, and never a report
    r.feed(P("\"gcode_state\":\"IDLE\",\"nozzle_temper\":25", true));
    CHECK(!r.st.silentTooLong(r.now));                         // a report proves that the session works
    r.advance(PM_SILENT_RECONNECT_MS - 1000, 5000);
    r.feed("{\"print\":{\"command\":\"gcode_line\",\"result\":\"success\"}}");
    CHECK(!r.st.silentTooLong(r.now));
    r.advance(2000);
    CHECK(r.st.silentTooLong(r.now));                          // an acknowledgement is not a report
    r.st.onFail(FailKind::NoData, 0, 0, r.now);                // what printer_client.cpp does next
    CHECK(!r.st.silentTooLong(r.now));
    CHECK(r.st.conn.attempt == 1 && r.st.ctr.reconnects == 1);
    r.connect();
    CHECK(!r.st.silentTooLong(r.now));                         // the new session starts with a full allowance
  }

  SECTION("recovery: absurd plate numbers and advice texts stay within bounds");
  {
    char t[40];
    shortJobTitle("plate_12.gcode", t, sizeof t); CHECK_STR(t, "Plate 12");
    shortJobTitle("plate_99999999999999999999.gcode", t, sizeof t); CHECK_STR(t, "Print job");
    for (int i = 0; i <= (int)FailKind::Other; i++) CHECK(strlen(failKindAdvice((FailKind)i)) < kAdviceCap);
  }
}
