# Troubleshooting

Start with the [build settings](../README.md#build-your-own). Change one thing at a time. A demo build uses simulated data and makes no printer connections.

| Symptom | What to check | How to confirm |
| --- | --- | --- |
| Missing lv_conf.h or LVGL API errors | Install LVGL 8.3.10. Put the supplied lv_conf.h beside the lvgl directory in the Arduino libraries folder. | Restart the IDE and compile again. |
| Sketch too big | Choose ESP32S3 Dev Module, 16 MB flash and Huge APP. | Verify that the build fits the 3 MB application partition. |
| Low memory or resets when both printers connect | Enable OPI PSRAM and upload again. | Both pages should remain responsive with both clients running. |
| Blank screen or no touch | Confirm V2 hardware with ST7789 and CST3530. Try PM_DEMO set to 1. | Swipe between demo pages. If this fails, troubleshoot the board before networking. |
| Demo badge stays on | Set PM_DEMO to 0 in monitor_config.h and upload again. | The simulated job should disappear. |
| Not set up | Copy monitor_config.example.h to monitor_config.h in the sketch folder. Check the field named on screen. | Rebuild after every edit. |
| Both printers waiting | Check the board's 2.4 GHz Wi-Fi connection. | Open Serial Monitor at 115200 baud and send d to inspect status locally. |
| Turned off while powered on | Check that the devices can hear local broadcasts. Guest Wi-Fi may isolate them. | Check the announcement count with d. A missing announcement alone cannot prove power state. |
| Unreachable | Compare the configured address with the printer's current LAN address. Check that local MQTT is available on the printer. | A live page should show current readings. Discovery alone does not confirm MQTT access. |
| Authentication failed | Verify the LAN access code belongs to the correct printer. | Rebuild and check that live data arrives. |
| TLS error | Check the printer serial number and network time. Keep certificate verification enabled. | Recheck the status after time sync. See [protocol notes](PROTOCOL.md). |
| Missing finish time | The clock may be unsynchronized or the report stale. | Wait for network time and a fresh printer report. |

If the issue persists, [open a bug report](https://github.com/alessandrohalabi113-dotcom/ESP32-Bambu-Printer-Monitor/issues/new/choose). Include the exact status label and the last step that worked. Keep credentials, printer identifiers, raw logs and binaries private.
