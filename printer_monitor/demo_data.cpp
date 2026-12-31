#include "demo_data.h"
#include "pm_build.h"

#if PM_DEMO
#include "net_manager.h"
#include "printer_hub.h"
#include "telemetry_parser.h"

using namespace pm;

// Scripted timeline (all numbers are INVENTED demo values):
//   P2S: printing "DEMO phone stand", progress advances every few seconds.
//   A1:  idle, then at t=45 s a job starts (heating -> printing), and at t=130 s it finishes: a banner appears while P2S is shown.
//   After 3 minutes the script restarts.
static uint32_t s_t0 = 0, s_lastSec = 0;
static int s_p2sPct = 37, s_p2sRem = 95;

static void feed(Slot s, const char *json) {
  Delta d;
  if (parseReport(json, strlen(json), d) == ParseResult::Ok) hubApply(s, d);
}

void demoStart() {
  parserInit();
  s_t0 = millis(); s_lastSec = 0; s_p2sPct = 37; s_p2sRem = 95;
  for (int i = 0; i < SLOTS; i++) { hubOnPhase((Slot)i, ConnPhase::Connecting); hubOnConnected((Slot)i); }
  feed(SLOT_P2S, "{\"print\":{\"command\":\"push_status\",\"msg\":0,\"gcode_state\":\"RUNNING\",\"stg_cur\":0,\"mc_percent\":37,\"mc_remaining_time\":95,"
                 "\"layer_num\":151,\"total_layer_num\":412,\"nozzle_temper\":219.6,\"nozzle_target_temper\":220,\"bed_temper\":60.1,\"bed_target_temper\":60,"
                 "\"chamber_temper\":35,\"spd_lvl\":2,\"wifi_signal\":\"-48dBm\",\"subtask_name\":\"DEMO phone stand with a long descriptive name v3\","
                 "\"gcode_file\":\"DEMO_stand.gcode.3mf\",\"print_error\":0,\"hms\":[],"
                 "\"ams\":{\"tray_now\":\"0\",\"ams\":[{\"id\":\"0\",\"humidity\":\"3\",\"tray\":[{\"id\":\"0\",\"tray_type\":\"PLA\",\"tray_color\":\"00AE86FF\",\"remain\":72},{\"id\":\"1\",\"tray_type\":\"PLA\",\"tray_color\":\"FFFFFFFF\",\"remain\":100}]}]}}}");
  feed(SLOT_A1, "{\"print\":{\"command\":\"push_status\",\"msg\":0,\"gcode_state\":\"IDLE\",\"stg_cur\":-1,\"mc_percent\":0,\"mc_remaining_time\":0,"
                "\"nozzle_temper\":25.2,\"nozzle_target_temper\":0,\"bed_temper\":24.4,\"bed_target_temper\":0,\"spd_lvl\":2,\"wifi_signal\":\"-61dBm\","
                "\"subtask_name\":\"\",\"print_error\":0,\"hms\":[]}}");
}

void demoTick() {
  const uint32_t t = (millis() - s_t0) / 1000;
  if (t == s_lastSec) return;
  s_lastSec = t;
  const uint32_t cyc = t % 180;
  char buf[320];
  if (cyc == 0 && t > 0) demoStart();
  // P2S: gentle temperature noise every second, progress every 6 s
  snprintf(buf, sizeof buf, "{\"print\":{\"command\":\"push_status\",\"msg\":1,\"nozzle_temper\":%d.%d,\"bed_temper\":60.%d}}", 219 + (int)(t % 2), (int)(t % 10), (int)(t % 4));
  feed(SLOT_P2S, buf);
  if (cyc % 6 == 0 && s_p2sPct < 99) {
    if (++s_p2sPct % 2 == 0 && s_p2sRem > 1) s_p2sRem--;
    snprintf(buf, sizeof buf, "{\"print\":{\"command\":\"push_status\",\"msg\":1,\"mc_percent\":%d,\"mc_remaining_time\":%d,\"layer_num\":%d}}", s_p2sPct, s_p2sRem, 151 + (s_p2sPct - 37) * 4);
    feed(SLOT_P2S, buf);
  }
  // A1 script
  if (cyc == 45) feed(SLOT_A1, "{\"print\":{\"command\":\"push_status\",\"msg\":1,\"gcode_state\":\"PREPARE\",\"stg_cur\":2,\"subtask_name\":\"DEMO benchy\",\"total_layer_num\":300,\"layer_num\":0,\"mc_percent\":0,\"bed_target_temper\":60,\"nozzle_target_temper\":220}}");
  if (cyc == 60) feed(SLOT_A1, "{\"print\":{\"command\":\"push_status\",\"msg\":1,\"gcode_state\":\"RUNNING\",\"stg_cur\":0,\"mc_remaining_time\":72}}");
  if (cyc > 60 && cyc < 130 && cyc % 4 == 0) {
    int pct = (int)((cyc - 60) * 100 / 70);
    snprintf(buf, sizeof buf, "{\"print\":{\"command\":\"push_status\",\"msg\":1,\"mc_percent\":%d,\"mc_remaining_time\":%d,\"layer_num\":%d,\"nozzle_temper\":220.%d,\"bed_temper\":60.%d}}",
             pct, 72 - (cyc - 60) * 72 / 70, pct * 3, (int)(cyc % 7), (int)(cyc % 5));
    feed(SLOT_A1, buf);
  }
  if (cyc == 130) feed(SLOT_A1, "{\"print\":{\"command\":\"push_status\",\"msg\":1,\"gcode_state\":\"FINISH\",\"mc_percent\":100,\"mc_remaining_time\":0,\"stg_cur\":255}}");
  if (cyc == 170) feed(SLOT_A1, "{\"print\":{\"command\":\"push_status\",\"msg\":1,\"gcode_state\":\"IDLE\",\"stg_cur\":-1}}");
}

#else
void demoStart() {}
void demoTick() {}
#endif
