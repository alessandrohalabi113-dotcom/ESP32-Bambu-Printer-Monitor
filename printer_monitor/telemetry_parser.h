// telemetry_parser - turns one MQTT payload (JSON text from device/<serial>/report) into a pm::Delta.
//
// Pure C++ (needs only ArduinoJson 7), compiled both into the firmware and into the host tests.
// It never touches shared state: the caller merges the Delta (printer_state.cpp).
//
// What it understands (field names from OpenBambuAPI mqtt.md and ha-bambulab pybambu/models.py - see
// docs/PROTOCOL.md; the P2S layout is NOT yet confirmed against a real capture):
//   print.{gcode_state,stg_cur,mc_percent,mc_remaining_time[min],layer_num,total_layer_num,
//          nozzle_temper,nozzle_target_temper,bed_temper,bed_target_temper,chamber_temper,
//          spd_lvl,wifi_signal,subtask_name,gcode_file,task_id,subtask_id,project_id,print_error,hms[],
//          gcode_file_prepare_percent, ams.{tray_now,ams[].{id,humidity,humidity_raw,temp,tray[]}}, vt_tray}
//   print.device.{extruder.info[].temp, bed.info.temp, ctc.info.temp}  (newer firmware, temps packed
//          as (target << 16) | current)
//   info.module[ota].sw_ver (get_version reply), event.event (client.connected / client.disconnected)
#pragma once
#include <stddef.h>
#include "pm_types.h"

namespace pm {

enum class ParseResult : uint8_t { Ok = 0, BadJson, NoMemory, NotAnObject };

// Call once at start-up from a single thread (builds the ArduinoJson filter). Safe to call again.
void parserInit();

// Parses `len` bytes of JSON text. `out` is reset first. On anything but Ok, `out` is left empty
// (kind == Unknown, nothing applied).
ParseResult parseReport(const char *json, size_t len, Delta &out);

const char *parseResultName(ParseResult r);

}  // namespace pm
