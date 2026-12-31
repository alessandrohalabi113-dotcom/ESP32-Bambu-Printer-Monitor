# Firmware history

These versions describe development milestones, including work before the public repository was created. For published downloads, see [Releases](https://github.com/alessandrohalabi113-dotcom/ESP32-Bambu-Printer-Monitor/releases).

## 0.4.0 — 2026-12-31

Pre-release: not checked on the board or with real printers yet.

### New

- `PM_TIMEZONE` sets the time zone for finish times, including daylight saving. Without it the monitor keeps using UTC+4, as before.
- The Details page and the serial report show which UTC offset is in use.

### Fixed

- A spool taken out of the AMS stayed on the Details page.
- A connection that stayed open without delivering any report was never renewed. It is now restarted after 11 minutes without a report.
- If memory was short at start-up, a printer never got its message buffer. The monitor now tries again.
- If the subscription could not be sent, the page waited for data that could never arrive. The monitor now reconnects.
- A paused print still showed a finish time. It now shows only the time left.
- On the page of a switched-off printer, the line under the name was cut off before the time it was about.
- Wide percentages such as 64% did not quite fit inside the progress ring. The ring is a little thinner now.
- The explanation of an unknown printer state was cut off.
- A `#` in a file name was treated as a colour code on the Details page and hid part of the name.
- When the announcement listener could not start, the monitor tried again in every pass of its main loop. It now waits 10 seconds.
- If the display memory could not be reserved, the monitor used screen elements that did not exist.
- Absurdly long plate numbers in file names could overflow.
- In the serial report, a settings warning ran into the word before it.

### Changed

- Diagnostics are collected only while the Details page is open, and network addresses once a second instead of four times.
- `lv_conf.h` lists only the settings this project needs. Copy the new file into your Arduino `libraries` folder when you update.

### For contributors

- The screen preview that the documentation mentioned now exists, in `test/preview`. It also checks the layout, the buttons and unnecessary redraws.
- Pictures of the screens are drawn again automatically when the user interface changes.
- The host tests can also be built with CMake.
- New tests cover time zones, removed spools, paused prints and silent connections.

## 0.3.0 — 2026-10-31

- Switched to a landscape layout with larger progress indicators and shorter job names.
- Added a screen orientation option for mounting the board either way up.

## 0.2.0 — 2026-10-31

- Follow local printer announcements when DHCP changes an address.
- Distinguish a likely powered-off printer from one that announces itself but cannot be reached.

## 0.1.1 — 2026-10-24

- Brought up the display, touch input and networking on the physical V2 board.
- Identified OPI PSRAM as necessary for two concurrent secure connections.

## 0.1.0

- First desktop-tested build of the dual-printer monitor, with a simulated display and synthetic telemetry.
