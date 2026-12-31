# Roadmap

## Check on real hardware

These need a board and a printer. Record the monitor version, the printer firmware and what happened, and leave private identifiers out.

- [ ] **Version 0.4.0 starts and connects.** Both pages show live readings, Details opens, and the finish time matches a local clock.
- [ ] **A full print on each printer.** Compare the screen with the printer at the start, in the middle and at the end. The banner should appear once.
- [ ] **Turning the A1 off and on.** The page should say "Turned off" and return to live readings without a restart of the monitor.
- [ ] **24 hours without a break.** Note resets, old readings and how long the monitor takes to recover.
- [ ] **How often printers report.** The limits for "old" readings are chosen, not measured.

The [protocol notes](docs/PROTOCOL.md#7-open-questions-that-need-a-live-capture) list more open questions about the printers.

## Ideas

- [ ] A printable case, once the fit, the USB opening and the touch area have been checked on a real print.
- [ ] Other printer models. A model joins the verified list only after a test on hardware.
- [ ] Entering the settings on the device, so that nobody has to compile the firmware.

[Report a result](https://github.com/alessandrohalabi113-dotcom/ESP32-Bambu-Printer-Monitor/issues/new/choose)
