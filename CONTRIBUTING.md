# Contributing

A reproducible hardware observation is useful even without a code change. Start with the [roadmap](ROADMAP.md) or [open an issue](https://github.com/alessandrohalabi113-dotcom/ESP32-Bambu-Printer-Monitor/issues/new/choose).

## Making a change

1. Fork the project and create a branch for one change. Keep the monitor read-only.
2. Use the [demo build](README.md#build-your-own) for UI changes. For parser changes, add a small synthetic fixture under test/fixtures and a regression test.
3. Run the [host tests](README.md#development). For firmware changes, compile with the documented board settings.
4. In your pull request, explain the problem, the change and how you checked it. Distinguish simulation from hardware checks. Include demo screenshots for visible changes.

## Before publishing

Inspect the staged diff. Do not commit monitor_config.h, compiled firmware, raw network captures, access codes, serial numbers, private network details or photos that show them. Replace sensitive data with invented examples.
