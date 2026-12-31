#include "check.h"
#include "rig.h"

using namespace pm;

static const char *RUN_FIELDS = "\"gcode_state\":\"RUNNING\",\"stg_cur\":0,\"mc_percent\":10,\"mc_remaining_time\":50,\"nozzle_temper\":220,\"bed_temper\":60,\"nozzle_target_temper\":220,\"bed_target_temper\":60";

void testState() {
  SECTION("state: delta merge keeps absent fields (never resets to 0/empty/Idle)");
  {
    Rig r;
    r.connect();
    r.feedFixture("a1_snapshot_running.synthetic.json");
    r.advance(2000);
    r.feedFixture("a1_delta_progress.synthetic.json");
    CHECK(r.st.gstate.v == GState::Running);                  // not in the delta -> unchanged
    CHECK(r.st.percent.v == 43);                              // in the delta -> updated
    CHECK_STR(r.st.jobName.v.s, "DEMO benchy");
    CHECK(r.st.bedTgt.known && r.st.bedTgt.v == 60);
    CHECK(r.st.layer.v == 124 && r.st.totalLayers.v == 300);
    CHECK(r.st.remainMin.v == 71);
    CHECK_EQ((int)r.st.nozzle.seenMs - (int)r.st.bedTgt.seenMs, 2000);   // per-field ages are kept
  }

  SECTION("state: Idle shows Ready, not a 0% job; first load shows Waiting");
  {
    Rig r;
    PrinterView v = r.view();
    CHECK(v.phase == Phase::Waiting && !v.hasData && !v.percentKnown);
    CHECK(v.link == Link::Waiting);
    r.connect();
    r.feedFixture("a1_snapshot_idle.synthetic.json");
    v = r.view();
    CHECK(v.phase == Phase::Idle);
    CHECK(!v.percentKnown && !v.remainKnown && !v.jobKnown);  // idle printer: no progress widgets
    CHECK(v.nozzle.known && v.nozzle.cur < 30);
    CHECK(v.nozzle.tgtKnown && v.nozzle.tgt == 0);             // a zero target is shown as a value
  }

  SECTION("state: chamber - absent sensor is unknown (never 0 C); A1 never shows one");
  {
    Rig a1;   // A1 payload contains chamber_temper:5 but the A1 has no chamber sensor
    a1.connect(); a1.feedFixture("a1_snapshot_running.synthetic.json");
    PrinterView v = a1.view();
    CHECK(!v.chamberSupported && !v.chamber.known);
    Rig p(SLOT_P2S, Model::P2S, "P2S");
    p.connect();
    p.feed(P(RUN_FIELDS));
    v = p.view();
    CHECK(v.chamberSupported && !v.chamber.known);             // P2S has a sensor but has not reported yet
    p.feedFixture("p2s_snapshot_printing_packed.synthetic.json");
    v = p.view();
    CHECK(v.chamber.known && v.chamber.cur == 35);
  }

  SECTION("state: remaining time is minutes, formatted, never counted down locally");
  {
    Rig r; r.connect();
    r.feedFixture("a1_snapshot_running.synthetic.json");
    PrinterView v = r.view();
    CHECK(v.remainKnown && v.remainMin == 72);
    char buf[24]; fmtRemaining(v.remainMin, buf, sizeof buf);
    CHECK_STR(buf, "1h 12m");
    r.advance(10000);                                          // 10 s later with no new report
    v = r.view();
    CHECK(v.remainMin == 72);                                  // frozen at the reported minute
    CHECK(v.etaKnown);
    CHECK_STR(v.etaText, "17:12");                             // 16:00 Dubai + 72 min, fixed at receipt
    r.advance(60000);                                          // report is now stale (30 s active threshold)
    v = r.view();
    CHECK(v.link == Link::Stale && v.dim);
    CHECK(!v.etaKnown);                                        // no clock-time promise from stale data
    CHECK(v.remainMin == 72);                                  // value kept, shown dimmed with its age
    CHECK(v.dataAgeMs >= 70000);
  }

  SECTION("state: 0 minutes while printing means 'estimating', not 'done'");
  {
    Rig r; r.connect();
    r.feed(P("\"gcode_state\":\"RUNNING\",\"mc_percent\":3,\"mc_remaining_time\":0", true));
    PrinterView v = r.view();
    CHECK(v.estimating && !v.remainKnown);
    CHECK(v.phase == Phase::Printing);
    r.feed(P("\"mc_percent\":100,\"mc_remaining_time\":0"));
    v = r.view();
    CHECK(v.phase == Phase::Printing);                          // 100% is not an authoritative Finished
    CHECK(v.percentKnown && v.percent == 100);
    CHECK(v.remainKnown && v.remainMin == 0);
    r.feed(P("\"gcode_state\":\"FINISH\""));
    CHECK(r.view().phase == Phase::Finished);
  }

  SECTION("state: staleness depends on activity; acks, info and events do not refresh data age");
  {
    Rig r; r.connect();
    r.feed(P(RUN_FIELDS, true));
    r.advance(20000);
    CHECK(r.view().link == Link::Live);
    // chatter that is NOT telemetry
    r.feed("{\"print\":{\"command\":\"gcode_line\",\"result\":\"success\"}}");
    r.feedFixture("info_get_version.synthetic.json");
    r.feed("{\"system\":{\"command\":\"ledctrl\"}}");
    r.advance(15000);
    PrinterView v = r.view();
    CHECK(v.link == Link::Stale);                              // 35 s since the last real report
    CHECK(r.st.ctr.rxIgnored >= 2);
    // recovery
    r.feed(P("\"nozzle_temper\":221"));
    CHECK(r.view().link == Link::Live);
  }
  {
    Rig r; r.connect();
    r.feed(P("\"gcode_state\":\"IDLE\",\"nozzle_temper\":25", true));
    r.advance(200000);
    CHECK(r.view().link == Link::Live);                        // quiet printers may stay silent for minutes
    r.advance(140000);
    CHECK(r.view().link == Link::Stale);                       // but not forever
  }

  SECTION("state: temperatures that should be moving but were not re-reported are flagged old");
  {
    Rig r; r.connect();
    r.feed(P(RUN_FIELDS, true));
    for (int i = 0; i < 12; i++) { r.advance(10000); r.feed(P("\"mc_percent\":11")); }   // progress keeps coming, temps do not
    PrinterView v = r.view();
    CHECK(v.link == Link::Live);                               // the stream is alive...
    CHECK(v.nozzle.old && v.bed.old);                          // ...but these two readings are old
    r.feed(P("\"nozzle_temper\":221"));
    v = r.view();
    CHECK(!v.nozzle.old && v.bed.old);
  }

  SECTION("state: after (re)connect, old data is not presented as live until current data arrives");
  {
    Rig r; r.connect();
    r.feed(P(RUN_FIELDS, true));
    CHECK(r.view().link == Link::Live);
    r.advance(5000);
    r.disconnect();
    PrinterView v = r.view();
    CHECK(v.link == Link::Reconnecting && v.dim && v.hasData);
    r.advance(8000);
    r.st.onPhase(ConnPhase::Connecting, r.now);
    CHECK(r.view().link == Link::Reconnecting);
    r.st.onConnected(r.now);
    v = r.view();
    CHECK(v.link == Link::Syncing && v.dim);                   // transport is back, telemetry is not
    r.advance(1000);
    r.feed(P("\"nozzle_temper\":222"));                        // a delta alone: still waiting for the snapshot
    CHECK(r.view().link == Link::Syncing);
    r.advance(1000);
    r.feed(P(RUN_FIELDS, true));                               // snapshot
    CHECK(r.view().link == Link::Live);
  }
  {
    Rig r; r.connect();                                         // printer answers deltas only: live after the fallback delay
    r.feed(P("\"gcode_state\":\"RUNNING\",\"mc_percent\":5"));
    CHECK(r.view().link == Link::Syncing);
    r.advance(PM_SYNC_FALLBACK_MS + 500);
    r.feed(P("\"mc_percent\":6"));
    CHECK(r.view().link == Link::Live);
  }

  SECTION("state: connection failures are told apart");
  {
    struct { FailKind k; Link l; } t[] = {
      {FailKind::Unreachable, Link::Unreachable}, {FailKind::Dns, Link::Unreachable}, {FailKind::PortClosed, Link::PortClosed},
      {FailKind::TlsVerify, Link::TlsError}, {FailKind::TlsHandshake, Link::TlsError}, {FailKind::AuthRejected, Link::AuthError},
      {FailKind::BrokerRefused, Link::BrokerRefused}, {FailKind::NoData, Link::NoData}, {FailKind::ClockNotSynced, Link::ClockNotSynced},
      {FailKind::NoWifi, Link::WifiDown}, {FailKind::BadConfig, Link::BadConfig}, {FailKind::LowMemory, Link::LowMemory},
      {FailKind::UnsupportedData, Link::Unsupported},
    };
    for (auto &c : t) {
      Rig r; r.st.onFail(c.k, 7, 0x08, r.now);
      PrinterView v = r.view();
      CHECK(v.link == c.l);
      CHECK(!v.hasData && !v.dim);                             // nothing to dim: no fabricated data
      CHECK(v.attempt == 1);
    }
    Rig r; r.connect();                                         // connected, subscribed, silence
    CHECK(r.view().link == Link::Waiting);
    r.advance(PM_NO_DATA_TIMEOUT_MS + 1000);
    CHECK(r.view().link == Link::NoData);
    r.feed(P("\"gcode_state\":\"IDLE\"", true));
    CHECK(r.view().link == Link::Live);
    Rig w; w.st.onPhase(ConnPhase::WaitWifi, w.now); CHECK(w.view().link == Link::WifiDown);
    w.st.onPhase(ConnPhase::WaitClock, w.now); CHECK(w.view().link == Link::ClockWait);
  }

  SECTION("state: explicit offline vs mere disconnect");
  {
    Rig r; r.connect();
    r.feed(P(RUN_FIELDS, true));
    r.feed("{\"event\":{\"event\":\"client.disconnected\"}}");
    CHECK(r.view().link == Link::Offline);
    r.feed(P("\"nozzle_temper\":30"));
    CHECK(r.view().link == Link::Live);                         // a real report proves it is back
    r.disconnect();
    CHECK(r.view().link == Link::Reconnecting);                 // our own connection loss is NOT "offline"
  }

  SECTION("state: bad attempts back off in the counters and clear on real data");
  {
    Rig r;
    r.st.onFail(FailKind::Unreachable, 0, 0, r.now); r.st.onFail(FailKind::Unreachable, 0, 0, r.now);
    CHECK(r.st.conn.attempt == 2);
    r.connect();
    CHECK(r.st.conn.attempt == 2);                              // connected is not yet "good"
    r.feed(P("\"gcode_state\":\"IDLE\"", true));
    CHECK(r.st.conn.attempt == 0 && r.st.conn.lastFail == FailKind::None);
  }

  SECTION("state: phases and sub-text");
  {
    struct { const char *f; Phase p; const char *sub; } t[] = {
      {"\"gcode_state\":\"PREPARE\",\"stg_cur\":2", Phase::Heating, "Heating bed"},
      {"\"gcode_state\":\"PREPARE\",\"stg_cur\":1", Phase::Preparing, "Auto bed leveling"},
      {"\"gcode_state\":\"INIT\"", Phase::Preparing, ""},
      {"\"gcode_state\":\"RUNNING\",\"stg_cur\":0", Phase::Printing, ""},
      {"\"gcode_state\":\"RUNNING\",\"stg_cur\":255", Phase::Printing, ""},
      {"\"gcode_state\":\"RUNNING\",\"stg_cur\":4", Phase::Printing, "Changing filament"},
      {"\"gcode_state\":\"RUNNING\",\"stg_cur\":7", Phase::Heating, "Heating nozzle"},
      {"\"gcode_state\":\"RUNNING\",\"stg_cur\":99", Phase::Printing, "Stage 99"},
      {"\"gcode_state\":\"PAUSE\",\"stg_cur\":16", Phase::Paused, "Paused by user"},
      {"\"gcode_state\":\"PAUSE\",\"stg_cur\":6", Phase::Attention, "Filament ran out"},
      {"\"gcode_state\":\"PAUSE\",\"stg_cur\":35", Phase::Attention, "Nozzle clog"},
      {"\"gcode_state\":\"FINISH\"", Phase::Finished, ""},
      {"\"gcode_state\":\"FAILED\",\"print_error\":50348044", Phase::Cancelled, ""},
      {"\"gcode_state\":\"FAILED\",\"print_error\":134250507", Phase::Failed, "Error 0800800B"},
      {"\"gcode_state\":\"WEIRD\"", Phase::Unknown, ""},
    };
    for (auto &c : t) {
      Rig r; r.connect(); r.feed(P(c.f, true));
      PrinterView v = r.view();
      CHECK(v.phase == c.p);
      CHECK_STR(v.subText, c.sub);
    }
    Rig r; r.connect(); r.feed(P("\"gcode_state\":\"WEIRD\"", true));
    PrinterView v = r.view();
    CHECK(v.stateOther);
    CHECK_STR(v.stateRaw, "WEIRD");
  }

  SECTION("state: job lifecycle - a new print never inherits the last print's name, layers or ETA");
  {
    Rig r; r.connect();
    r.feedFixture("a1_snapshot_running.synthetic.json");
    r.advance(1000);
    r.feed(P("\"gcode_state\":\"FINISH\",\"mc_percent\":100,\"mc_remaining_time\":0"));
    PrinterView v = r.view();
    CHECK(v.phase == Phase::Finished && v.jobKnown);            // the finished job's name is still shown while Finished
    CHECK(r.st.jobSerial == 0);
    r.advance(10 * 60 * 1000);                                  // long time passes
    // new job starts: state flips first, metadata arrives later
    r.feed(P("\"gcode_state\":\"PREPARE\",\"stg_cur\":2"));
    CHECK(r.last.jobChanged && r.st.jobSerial == 1);
    v = r.view();
    CHECK(!v.jobKnown);                                         // old name gone
    CHECK(!v.layerKnown);                                       // old layers gone
    CHECK(!r.st.percent.known && !r.st.remainMin.known);        // progress of the previous job gone too
    CHECK(v.nozzle.known);                                      // unrelated telemetry is preserved
    CHECK(r.st.ams.known);
    r.advance(2000);
    r.feed(P("\"subtask_name\":\"Second job\",\"gcode_file\":\"second.gcode\",\"total_layer_num\":50,\"layer_num\":0,\"mc_percent\":0"));
    v = r.view();
    CHECK_STR(v.job, "Second job");
    CHECK(v.layerKnown && v.totalLayers == 50 && v.layer == 0);
    CHECK(v.percentKnown && v.percent == 0);
  }
  {
    Rig r; r.connect();                                         // metadata announced a moment BEFORE the state flips belongs to the new job
    r.feed(P("\"gcode_state\":\"FINISH\",\"subtask_name\":\"Old job\",\"total_layer_num\":10", true));
    r.advance(5 * 60 * 1000);
    r.feed(P("\"subtask_name\":\"New job\",\"total_layer_num\":99"));
    r.advance(3000);
    r.feed(P("\"gcode_state\":\"RUNNING\""));
    CHECK(r.last.jobChanged);
    CHECK_STR(r.st.jobName.v.s, "New job");
    CHECK(r.st.totalLayers.known && r.st.totalLayers.v == 99);
  }
  {
    Rig r; r.connect();                                         // re-sent snapshot with an unchanged name must not look like fresh metadata
    r.feed(P("\"gcode_state\":\"FINISH\",\"subtask_name\":\"Same name\",\"total_layer_num\":10", true));
    r.advance(5 * 60 * 1000);
    r.feed(P("\"gcode_state\":\"FINISH\",\"subtask_name\":\"Same name\",\"total_layer_num\":10", true));   // periodic pushall
    r.advance(3000);
    r.feed(P("\"gcode_state\":\"RUNNING\""));
    CHECK(r.last.jobChanged);
    CHECK(!r.st.jobName.known && !r.st.totalLayers.known);       // cleared; a snapshot after the job change will refill them
    bool w, p; CHECK(r.st.probeDue(r.now, w, p) && p);           // ...and one is requested
  }
  {
    Rig r; r.connect();                                         // joining mid-print: nothing to clear, no fake job change
    r.feed(P("\"gcode_state\":\"RUNNING\",\"subtask_name\":\"Midway\",\"mc_percent\":55", true));
    CHECK(!r.last.jobChanged && r.st.jobSerial == 0);
    CHECK_STR(r.view().job, "Midway");
  }
  {
    Rig r; r.connect();                                         // a different real job id while active = job swap
    r.feed(P("\"gcode_state\":\"RUNNING\",\"task_id\":\"100\",\"subtask_name\":\"A\",\"mc_percent\":55,\"layer_num\":30", true));
    r.advance(60000);
    r.feed(P("\"task_id\":\"0\""));                              // "0"/empty is not an identity
    CHECK(!r.last.jobChanged);
    r.feed(P("\"task_id\":\"101\",\"subtask_name\":\"B\""));
    CHECK(r.last.jobChanged);
    CHECK_STR(r.st.jobName.v.s, "B");
    CHECK(!r.st.layer.known);                                    // layer belonged to job A
  }

  SECTION("state: printer restart (state resets to idle after reconnect)");
  {
    Rig r; r.connect();
    r.feed(P(RUN_FIELDS, true));
    r.disconnect(); r.advance(30000);
    r.st.onPhase(ConnPhase::Connecting, r.now); r.st.onConnected(r.now);
    r.advance(1000);
    r.feed(P("\"gcode_state\":\"IDLE\",\"stg_cur\":-1,\"mc_percent\":0,\"nozzle_temper\":25", true));
    PrinterView v = r.view();
    CHECK(v.phase == Phase::Idle && v.link == Link::Live);
    CHECK(!v.jobKnown && !v.percentKnown);
  }

  SECTION("state: AMS merge");
  {
    Rig r; r.connect();
    r.feedFixture("a1_snapshot_running.synthetic.json");
    PrinterView v = r.view();
    CHECK(v.amsKnown && v.unitCount == 1 && v.unitHumIdx[0] == 4 && v.unitHumPct[0] == -1);
    CHECK(v.trayCount == 3);                                     // the empty 4th slot is not listed
    CHECK(v.trays[1].active && !v.trays[0].active);              // tray_now = "1"
    CHECK(v.trays[1].remain == -1);
    // delta: only tray 0's remain changes; everything else is kept
    r.feed(P("\"ams\":{\"ams\":[{\"id\":\"0\",\"tray\":[{\"id\":\"0\",\"remain\":83}]}]}"));
    v = r.view();
    CHECK(v.trayCount == 3 && v.trays[0].remain == 83);
    CHECK_STR(v.trays[0].type, "PLA");
    CHECK(v.unitHumIdx[0] == 4);
    // external spool active
    r.feed(P("\"ams\":{\"tray_now\":\"254\"},\"vt_tray\":{\"id\":\"254\",\"tray_type\":\"PETG\",\"tray_color\":\"112233FF\",\"remain\":-1}"));
    v = r.view();
    CHECK(v.extPresent && v.ext.active);
    CHECK_STR(v.ext.type, "PETG");
    // a full snapshot without any AMS clears it (accessory removed) and does not crash
    r.feedFixture("a1_snapshot_idle.synthetic.json");
    v = r.view();
    CHECK(v.unitCount == 1 && v.trayCount == 1);
    r.feed(P("\"gcode_state\":\"IDLE\"", true));
    v = r.view();
    CHECK(!v.amsKnown && v.trayCount == 0);
  }

  SECTION("state: two printers fed interleaved messages never mix");
  {
    Rig a(SLOT_P2S, Model::P2S, "P2S"), b(SLOT_A1, Model::A1, "A1");
    a.connect(); b.connect();
    for (int i = 0; i < 20; i++) {
      a.advance(500); b.advance(300);
      a.feed(P(("\"gcode_state\":\"RUNNING\",\"mc_percent\":" + std::to_string(i) + ",\"subtask_name\":\"P2S job\"").c_str()));
      b.feed(P(("\"gcode_state\":\"IDLE\",\"mc_percent\":0,\"nozzle_temper\":" + std::to_string(25 + i % 3)).c_str()));
    }
    PrinterView va = a.view(), vb = b.view();
    CHECK(va.slot == SLOT_P2S && vb.slot == SLOT_A1);
    CHECK_STR(va.name, "P2S"); CHECK_STR(vb.name, "A1");
    CHECK(va.phase == Phase::Printing && vb.phase == Phase::Idle);
    CHECK(va.percentKnown && va.percent == 19);
    CHECK(!vb.percentKnown && !vb.jobKnown);
    CHECK(!a.st.nozzle.known);
  }

  SECTION("state: counters and field rejection bookkeeping");
  {
    Rig r; r.connect();
    r.feedFixture("junk_types.synthetic.json");
    CHECK(r.st.ctr.rxFieldReject >= 8);
    r.feed("not json"); CHECK(r.lastParse != ParseResult::Ok);
  }

  SECTION("state: read-only probe schedule is bounded");
  {
    Rig r;
    bool w = false, p = false;
    CHECK(!r.st.probeDue(r.now, w, p));                          // not connected: nothing to send
    r.connect();
    CHECK(r.st.probeDue(r.now, w, p) && w && p);                 // once per connection: get_version + pushall
    r.st.probeSent(r.now, w, p);
    CHECK(!r.st.probeDue(r.now, w, p));
    r.feed(P(RUN_FIELDS, true));
    r.advance(25000, 1000);                                      // an active printer silent for 25 s, but the last pushall was 25 s ago
    CHECK(!r.st.probeDue(r.now, w, p));                          // -> the 60 s minimum gap still holds: no extra probe yet
    r.advance(40000, 1000);                                      // silent for 65 s now
    CHECK(r.st.probeDue(r.now, w, p) && p && !w);                // -> one extra read-only probe
    r.st.probeSent(r.now, false, true);
    CHECK(!r.st.probeDue(r.now, w, p));                          // and not again at once
  }
  {
    Rig r; r.connect();
    bool w, p;
    r.st.probeDue(r.now, w, p); r.st.probeSent(r.now, w, p);
    r.feed(P(RUN_FIELDS, true));
    for (int i = 0; i < 12; i++) { r.advance(10000); r.feed(P("\"mc_percent\":12")); }   // data keeps flowing for 2 minutes
    CHECK(!r.st.probeDue(r.now, w, p));                          // not silent, not yet 5 minutes: no probe
    for (int i = 0; i < 20; i++) { r.advance(10000); r.feed(P("\"mc_percent\":13")); }
    CHECK(r.st.probeDue(r.now, w, p) && p);                      // 5 minutes since the last pushall: periodic probe
    r.st.probeSent(r.now, false, true);
    CHECK(!r.st.probeDue(r.now, w, p));
    // reconnect flapping must not hammer the printer
    r.disconnect(); r.st.onConnected(r.now);
    bool due = r.st.probeDue(r.now, w, p);
    CHECK(!due || (w && !p));                                    // get_version may be re-asked; pushall waits for the 10 s gap
    r.advance(11000, 1000);
    CHECK(r.st.probeDue(r.now, w, p) && p);
  }
}
