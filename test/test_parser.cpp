#include "check.h"
#include "rig.h"

using namespace pm;

static Delta parse(const std::string &s, ParseResult *r = nullptr) {
  Delta d; ParseResult pr = parseReport(s.data(), s.size(), d);
  if (r) *r = pr;
  return d;
}

void testParser() {
  parserInit();

  SECTION("parser: A1 full snapshot (synthetic, flat layout)");
  {
    ParseResult r; Delta d = parse(loadFixture("a1_snapshot_running.synthetic.json"), &r);
    CHECK(r == ParseResult::Ok);
    CHECK(d.kind == MsgKind::PrintStatus);
    CHECK(d.full);
    CHECK(d.gstate.has && d.gstate.v == GState::Running);
    CHECK_STR(d.gstateRaw.v.s, "RUNNING");
    CHECK(d.stage.has && d.stage.v == 0);
    CHECK(d.percent.has && d.percent.v == 42);
    CHECK(d.remainMin.has && d.remainMin.v == 72);          // minutes
    CHECK(d.layer.has && d.layer.v == 120 && d.totalLayers.has && d.totalLayers.v == 300);
    CHECK_NEAR(d.nozzle.v, 219.8, 0.01); CHECK_NEAR(d.nozzleTgt.v, 220, 0.01);
    CHECK_NEAR(d.bed.v, 59.9, 0.01); CHECK_NEAR(d.bedTgt.v, 60, 0.01);
    CHECK(d.chamber.has);                                    // parsed; hiding it for the A1 is the view's job
    CHECK(d.speedLvl.has && d.speedLvl.v == 2);
    CHECK(d.wifiDbm.has && d.wifiDbm.v == -53);
    CHECK_STR(d.subtaskName.v.s, "DEMO benchy");
    CHECK_STR(d.gcodeFile.v.s, "DEMO_benchy.gcode.3mf");
    CHECK(d.printError.has && d.printError.v == 0);
    CHECK(d.hasHms && d.hmsCount == 0);
    CHECK(d.ams.has && d.ams.hasTrayNow && d.ams.trayNow == 1);
    CHECK(d.ams.unit[0].present && d.ams.unit[0].humidityIdx == 4 && (d.ams.unit[0].mask & 1));
    CHECK(!(d.ams.unit[0].mask & 2));                        // no humidity percentage reported: never invented from the index
    CHECK(d.ams.unit[0].tempC == 23);
    CHECK_STR(d.ams.unit[0].tray[0].type, "PLA");
    CHECK_EQ((int)d.ams.unit[0].tray[0].rgb, 0xFF6A13);
    CHECK_EQ((int)d.ams.unit[0].tray[0].remain, 85);
    CHECK_EQ((int)d.ams.unit[0].tray[1].remain, -1);        // non-RFID spool: unknown, not 0
    CHECK(d.ams.unit[0].tray[3].mask & 8); CHECK(!d.ams.unit[0].tray[3].exists);   // empty slot
    CHECK(d.ams.hasExt && !d.ams.ext.exists);
    CHECK(d.rejected == 0);
  }

  SECTION("parser: delta carries only what changed");
  {
    Delta d = parse(loadFixture("a1_delta_progress.synthetic.json"));
    CHECK(d.kind == MsgKind::PrintStatus);
    CHECK(!d.full);
    CHECK(d.percent.has && d.percent.v == 43);
    CHECK(!d.gstate.has && !d.stage.has && !d.subtaskName.has && !d.bedTgt.has && !d.ams.has);
    CHECK_EQ((int)d.applied, 5);
  }

  SECTION("parser: P2S packed temperatures, chamber, humidity index vs percent (synthetic)");
  {
    Delta d = parse(loadFixture("p2s_snapshot_printing_packed.synthetic.json"));
    CHECK(d.full);
    CHECK_NEAR(d.nozzle.v, 220, 0.01); CHECK_NEAR(d.nozzleTgt.v, 220, 0.01);
    CHECK_NEAR(d.bed.v, 60, 0.01); CHECK_NEAR(d.bedTgt.v, 60, 0.01);
    CHECK_NEAR(d.chamber.v, 35, 0.01); CHECK_NEAR(d.chamberTgt.v, 0, 0.01);
    CHECK(d.chamberTgt.has);                                  // a legitimate zero target is a value
    CHECK(d.ams.unit[0].humidityIdx == 3 && d.ams.unit[0].humidityPct == 38 && d.ams.unit[0].mask == 7);
    CHECK_STR(d.taskId.v.s, "123456");
    CHECK(strlen(d.subtaskName.v.s) > 40);
  }

  SECTION("parser: flat temps are overridden by packed temps in the same message");
  {
    Delta d = parse("{\"print\":{\"nozzle_temper\":100.4,\"device\":{\"extruder\":{\"info\":[{\"id\":0,\"temp\":14418140}]}}}}");
    CHECK_NEAR(d.nozzle.v, 220, 0.01);
  }

  SECTION("parser: info and event messages");
  {
    Delta d = parse(loadFixture("info_get_version.synthetic.json"));
    CHECK(d.kind == MsgKind::InfoVersion);
    CHECK_STR(d.fwVersion.v.s, "01.01.50.40");
    CHECK(d.applied == 0);
    Delta e = parse("{\"event\":{\"event\":\"client.disconnected\"}}");
    CHECK(e.kind == MsgKind::Event && e.eventOffline && !e.eventOnline);
    Delta e2 = parse("{\"event\":{\"event\":\"client.connected\"}}");
    CHECK(e2.eventOnline);
  }

  SECTION("parser: acks and unknown objects carry no telemetry");
  {
    Delta d = parse("{\"print\":{\"command\":\"gcode_line\",\"result\":\"success\",\"sequence_id\":\"5\"}}");
    CHECK(d.kind == MsgKind::PrintOther && d.applied == 0);
    Delta e = parse("{\"system\":{\"command\":\"get_access_code\"}}");
    CHECK(e.kind == MsgKind::Other && e.applied == 0);
    Delta f = parse("{\"print\":{}}");
    CHECK(f.kind == MsgKind::PrintStatus && f.applied == 0);
  }

  SECTION("parser: zero is a value, unknown is absence");
  {
    Delta d = parse(P("\"mc_percent\":0,\"nozzle_target_temper\":0,\"layer_num\":0,\"mc_remaining_time\":0"));
    CHECK(d.percent.has && d.percent.v == 0);
    CHECK(d.nozzleTgt.has && d.nozzleTgt.v == 0);
    CHECK(d.layer.has && d.layer.v == 0);
    CHECK(d.remainMin.has && d.remainMin.v == 0);
    CHECK(!d.bed.has && !d.chamber.has);
    Delta f = parse(P("\"mc_percent\":42.0"));
    CHECK(f.percent.has && f.percent.v == 42);                // a whole-number float is fine
  }

  SECTION("parser: invalid types, ranges and sentinels are rejected without side effects");
  {
    ParseResult r; Delta d = parse(loadFixture("junk_types.synthetic.json"), &r);
    CHECK(r == ParseResult::Ok);
    CHECK(!d.gstate.has);                                      // array instead of string
    CHECK(!d.percent.has);                                     // "abc"
    CHECK(!d.remainMin.has);                                   // -5
    CHECK(!d.layer.has);                                       // 1.5 is not a layer count
    CHECK(!d.nozzle.has);                                      // 99999 C
    CHECK(!d.bed.has);                                         // null
    CHECK(!d.wifiDbm.has);                                     // "strong"
    CHECK(!d.printError.has);                                  // negative
    CHECK(!d.stage.has);                                       // "x"
    CHECK(!d.ams.hasTrayNow);                                  // 9999
    CHECK(d.hasHms && d.hmsCount == 1);                        // one valid entry among invalid ones
    CHECK(d.rejected >= 8);
    CHECK(!d.ams.unit[0].present);                             // unit id 7 is outside the supported range
    Delta s = parse(P("\"mc_percent\":\"50\""));
    CHECK(!s.percent.has && s.rejected == 1);                  // numbers must be numbers where Bambu sends numbers
    Delta t = parse(P("\"mc_percent\":101,\"spd_lvl\":9,\"stg_cur\":300"));
    CHECK(!t.percent.has && !t.speedLvl.has && !t.stage.has);
  }

  SECTION("parser: unknown state text stays unknown");
  {
    Delta d = parse(P("\"gcode_state\":\"BOGUS\""));
    CHECK(d.gstate.has && d.gstate.v == GState::Other);
    CHECK_STR(d.gstateRaw.v.s, "BOGUS");
    Delta e = parse(P("\"gcode_state\":\"\""));
    CHECK(!e.gstate.has);
    Delta f = parse(P("\"gcode_state\":\"running\""));
    CHECK(f.gstate.has && f.gstate.v == GState::Running);      // case-insensitive
  }

  SECTION("parser: malformed input");
  {
    ParseResult r;
    parse("", &r); CHECK(r != ParseResult::Ok);
    parse("{", &r); CHECK(r != ParseResult::Ok);
    parse("{\"print\":{\"mc_percent\":4", &r); CHECK(r != ParseResult::Ok);   // truncated in the middle of a value
    parse("not json at all", &r); CHECK(r != ParseResult::Ok);
    parse("[1,2,3]", &r); CHECK(r == ParseResult::NotAnObject);
    parse("null", &r); CHECK(r != ParseResult::Ok);
    parse("{\"print\":{\"mc_percent\":4}} trailing", &r);
    std::string deep; for (int i = 0; i < 40; i++) deep += "{\"a\":"; deep += "1"; for (int i = 0; i < 40; i++) deep += "}";
    parse(deep, &r); CHECK(r != ParseResult::Ok);               // nesting limit
    std::string bin = std::string("{\"print\":{\"subtask_name\":\"") + std::string("\x01\x02\x03", 3) + "x\"}}";
    Delta d = parse(bin, &r);                                   // control characters: bad JSON or sanitised, never a crash
    if (r == ParseResult::Ok && d.subtaskName.has) { CHECK(strchr(d.subtaskName.v.s, 1) == nullptr); }
    Delta ok = parse(P("\"mc_percent\":7"));                    // parser still works after errors
    CHECK(ok.percent.has && ok.percent.v == 7);
  }

  SECTION("parser: very large reports (AMS heavy / 500 HMS entries) parse and are bounded");
  {
    std::string big = "{\"print\":{\"command\":\"push_status\",\"msg\":0,\"gcode_state\":\"RUNNING\",\"hms\":[";
    for (int i = 0; i < 500; i++) { if (i) big += ","; big += "{\"attr\":" + std::to_string(50331904 + i) + ",\"code\":65543}"; }
    big += "],\"padding\":\"";
    big.append(30000, 'x');
    big += "\"}}";
    ParseResult r; Delta d = parse(big, &r);
    CHECK(r == ParseResult::Ok);
    CHECK(d.hmsCount == 255);                                   // count saturates, only the first HMS_MAX are stored
    CHECK(d.hms[0].attr == 50331904u && d.hms[HMS_MAX - 1].attr == 50331904u + (HMS_MAX - 1));
    CHECK(d.gstate.has && d.gstate.v == GState::Running);
  }

  SECTION("parser: UTF-8 job names are cut on a character boundary and control characters removed");
  {
    std::string name;
    for (int i = 0; i < 60; i++) name += "\xE6\x89\x93";        // 60 x U+6253 = 180 bytes, cap is 95
    Delta d = parse(P(("\"subtask_name\":\"" + name + "\"").c_str()));
    CHECK(d.subtaskName.has);
    size_t n = strlen(d.subtaskName.v.s);
    CHECK(n <= 95 && n % 3 == 0 && n > 0);                       // whole characters only
    Delta e = parse(P("\"subtask_name\":\"a\\u0001b\\nc\""));
    CHECK(e.subtaskName.has);
    CHECK_STR(e.subtaskName.v.s, "a b c");
  }

  SECTION("parser: AMS extras - HT ids ignored, tray_now variants");
  {
    Delta d = parse(P("\"ams\":{\"tray_now\":\"254\",\"ams\":[{\"id\":\"128\",\"tray\":[{\"id\":\"0\",\"tray_type\":\"PLA\"}]}]}"));
    CHECK(d.ams.hasTrayNow && d.ams.trayNow == 254);
    CHECK(d.ams.nUnits == 0);
    Delta e = parse(P("\"ams\":{\"tray_now\":255}"));
    CHECK(e.ams.hasTrayNow && e.ams.trayNow == 255);
  }
}
