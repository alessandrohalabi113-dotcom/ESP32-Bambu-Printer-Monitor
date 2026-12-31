# ESP32 Bambu Printer Monitor

I built this because I wanted to glance over at my desk and see how my P2S and A1 were doing without having to pull out my phone every time.

The monitor keeps both printers connected over local Wi-Fi using MQTT over TLS. Swipe or tap to switch between them. Each printer gets the full 2.8-inch screen, with a shortened job name and live print progress. Once flashed, the display runs on its own without a PC or cloud login.

**Read-only.** The screen displays printer data. It cannot start, pause or stop a print.

| P2S demo | A1 demo |
| --- | --- |
| ![P2S print progress](docs/screens/p2s_printing.png) | ![A1 print progress](docs/screens/a1_printing.png) |

These are rendered previews using demo data.

## What works

Both the P2S and A1 have displayed live data on the board. Full print cycles, extended uptime and automatic A1 reconnection after power-off still need more hardware testing. Other printer models are unverified.

## Build your own

You'll need a Waveshare ESP32-S3-Touch-LCD-2.8 **V2** with ST7789 display and CST3530 touch, a USB data cable and a 2.4 GHz Wi-Fi network.

1. In Arduino IDE 2, install esp32 by Espressif Systems 3.3.12, LVGL 8.3.10 and ArduinoJson 7.4.3.
2. Copy `libraries_extra/lv_conf.h` into your Arduino libraries directory alongside the `lvgl` folder. Back up any existing configuration first.
3. Inside `printer_monitor/`, copy `monitor_config.example.h` to `monitor_config.h`. Set `PM_DEMO` to 1 to try the interface without entering credentials.
4. Open `printer_monitor/printer_monitor.ino` and apply the settings below. Select the board's USB port and click Upload. Flashing replaces the current firmware.
5. For live readings, set `PM_DEMO` to 0. Enter your Wi-Fi details and each printer's IP address, serial number and LAN access code in the private configuration file. Upload again with both printers reachable on the local network.

| Arduino setting | Value |
| --- | --- |
| Board | ESP32S3 Dev Module |
| USB CDC On Boot | Enabled |
| Flash size | 16 MB |
| Partition scheme | Huge APP (3MB No OTA/1MB SPIFFS) |
| PSRAM | OPI PSRAM |
| Flash mode | QIO 80 MHz |
| Upload speed | 921600 or 460800 |
| Serial monitor | 115200 baud |

**If you see Low memory**, check OPI PSRAM first. The two secure printer connections need that extra memory.

## Before sharing changes

Keep `monitor_config.h`, compiled firmware and raw serial logs private. Share only the example configuration with blank or fictional values. When reporting a bug, include the board revision, printer model, firmware version and what you saw on screen.

## Development

See the [architecture](docs/ARCHITECTURE.md) and [local printer protocol](docs/PROTOCOL.md). To run the host tests on Windows, install a C++17 compiler and ArduinoJson, then run the following in PowerShell from the repository root.

```powershell
.\test\run_tests.ps1 -Compiler g++
```

The test runner uses synthetic fixtures and disables the local configuration. Use `-ArduinoJson` to specify a different ArduinoJson source directory.

## License

Original project code is available under the [MIT License](LICENSE). Third-party components retain their respective licenses. This is an independent project unaffiliated with Bambu Lab.
