# Contributing

A careful observation on real hardware helps as much as code. The [roadmap](ROADMAP.md) lists what still needs checking. You can also [open an issue](https://github.com/alessandrohalabi113-dotcom/ESP32-Bambu-Printer-Monitor/issues/new/choose).

## Two rules

1. **Keep the monitor read-only.** It must never control a printer or change its settings.
2. **Keep private data out.** Do not commit `monitor_config.h`, compiled firmware, raw network captures, access codes, serial numbers, private network details or photos that show them. Use invented examples instead.

## Making a change

1. Fork the project and create a branch for one change.
2. Run the tests. For firmware changes, also compile with the [documented settings](README.md#build-your-own).
3. If you change how a printer message is read, add a small invented message to `test/fixtures` and a test for it.
4. If you change a screen, render the pictures again.
5. In the pull request, say what you checked on a PC and what you checked on hardware.

The [architecture notes](docs/ARCHITECTURE.md) explain which file does what.

## Running the tests

With PowerShell and any C++17 compiler for your PC:

```powershell
.\test\run_tests.ps1 -Compiler g++
```

It looks for ArduinoJson in your Arduino libraries. Use `-ArduinoJson` for another folder, and `-Sanitize` to also catch undefined behaviour.

Or with CMake, which downloads the libraries itself:

```
cmake -S test -B test/build/cmake
cmake --build test/build/cmake --parallel
ctest --test-dir test/build/cmake --output-on-failure
```

## Rendering the screens

The preview draws the real `ui_pages.cpp` on your PC and needs CMake and zlib. After the commands above:

```
cmake --build test/build/cmake --target screens
```

This updates `docs/screens`. It also fails if something overlaps, a button stops working, or unchanged data causes a redraw. The scenes are defined in `test/preview/preview.cpp`.

## Compiling without the Arduino IDE

`arduino-cli compile printer_monitor` uses the board settings in `printer_monitor/sketch.yaml`. Install the ESP32 core and the two libraries first, in the versions listed in the README.

## Style

- Two spaces, short functions, and comments that explain *why*.
- Logic goes into the modules without Arduino code, so that it can be tested on a PC.
- Screens show "unknown" or "old" rather than a value that might be wrong.
