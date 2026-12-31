// Test rig: one printer's state + event detector fed by JSON strings with a controllable monotonic clock.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>
#include "../printer_monitor/telemetry_parser.h"
#include "../printer_monitor/printer_state.h"
#include "../printer_monitor/printer_view.h"
#include "../printer_monitor/notifications.h"

#ifndef FIXTURE_DIR
#define FIXTURE_DIR "fixtures"                  // relative to the working directory (run_tests.ps1 runs from test/)
#endif
inline std::string loadFixture(const char *name) {
  std::string path = std::string(FIXTURE_DIR) + "/" + name;
  FILE *f = fopen(path.c_str(), "rb");
  if (!f) { printf("  cannot open fixture %s\n", path.c_str()); return ""; }
  std::string s; char buf[4096]; size_t n;
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) s.append(buf, n);
  fclose(f);
  return s;
}

struct Rig {
  pm::PrinterState st;
  pm::EventDetector ev;
  pm::WallClock wall;
  uint32_t now = 100000;                        // arbitrary non-zero monotonic start
  std::vector<pm::Event> events;
  pm::ApplyInfo last;
  pm::ParseResult lastParse = pm::ParseResult::Ok;

  explicit Rig(pm::Slot s = pm::SLOT_A1, pm::Model m = pm::Model::A1, const char *name = "A1") {
    pm::parserInit();
    st.init(s, m, name);
    ev.init(s, now);
    wall.valid = true; wall.epochUtc = 1792411200;     // 2026-10-19 12:00 UTC = 16:00 Dubai
  }
  void connect() { st.onPhase(pm::ConnPhase::Connecting, now); st.onConnected(now); }
  void disconnect() { st.onDisconnected(now); }
  void tickEvents() { pm::Event e[2]; int n = ev.tick(st, now, e); for (int i = 0; i < n; i++) events.push_back(e[i]); }
  void advance(uint32_t ms, uint32_t step = 500) {
    while (ms > 0) { uint32_t d = ms < step ? ms : step; now += d; ms -= d; tickEvents(); }
  }
  pm::ApplyInfo feed(const std::string &json) {
    pm::Delta d;
    lastParse = pm::parseReport(json.data(), json.size(), d);
    if (lastParse != pm::ParseResult::Ok) { last = pm::ApplyInfo(); return last; }
    wall.epochUtc += 0;
    last = st.applyDelta(d, now, wall);
    pm::Event e[2]; int n = ev.onDelta(st, last, now, e);
    for (int i = 0; i < n; i++) events.push_back(e[i]);
    return last;
  }
  pm::ApplyInfo feedFixture(const char *name) { return feed(loadFixture(name)); }
  pm::PrinterView view() { pm::PrinterView v; pm::makeView(st, now, wall, v); return v; }
  int count(pm::EventKind k) const { int c = 0; for (auto &e : events) if (e.kind == k) c++; return c; }
};

// "print" message builder
inline std::string P(const char *fields, bool full = false) {
  return std::string("{\"print\":{\"command\":\"push_status\",\"msg\":") + (full ? "0" : "1") + (fields && *fields ? "," : "") + fields + "}}";
}
