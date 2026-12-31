// job_title - turns a print's long job / file name into a short title for the main screen. Pure C++ (host-tested).
//
//   "0.4mm_PLA_Bambu_Lab_A1_Cute_Dragon_v2_plate_1_1h23m.gcode.3mf"  ->  "Cute Dragon"
//   "Cable_Clip_x4_PETG_0.2mm_layer"                                  ->  "Cable Clip x4"
//
// It is a rule-based clean-up done on the device (no internet, no AI): it removes the folder, file extensions, nozzle sizes,
// layer heights, materials, printer models, plate numbers, version tags and print times, splits CamelCase, and keeps at most
// a few words. Nothing is invented: every word in the result comes from the original name. The full name stays in Details.
#pragma once
#include <stddef.h>

namespace pm {

// out gets the short title; if nothing meaningful is left: "Plate N" when a plate number was found, else "Print job".
void shortJobTitle(const char *name, char *out, size_t n);

}  // namespace pm
