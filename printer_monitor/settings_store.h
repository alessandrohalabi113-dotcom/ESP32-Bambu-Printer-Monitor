// settings_store - the monitor's own NVS namespace ("prmon"). Only DELIBERATE settings are ever written (touch calibration, nothing
// else in v0.1): live telemetry, the selected page and the like are never persisted, so flash is not worn and old data can
// never come back looking fresh after a reboot.
//
// The old Study Tracker project used the namespace "sttrk"; this module only READS its touch calibration (never writes or erases
// anything there) so the already-calibrated panel does not need to be calibrated again.
#pragma once
#include <Arduino.h>
#include "board_touch.h"

bool storeInit();
// Loads the calibration: own namespace first, otherwise a plausible one imported (read-only) from the Study Tracker namespace.
// Returns true and fills `out` if a calibration was found. `imported` tells where it came from.
bool storeLoadCal(TouchCal &out, bool &imported);
bool storeSaveCal(const TouchCal &c);
bool storeClearCal();                // removes OUR copy only
