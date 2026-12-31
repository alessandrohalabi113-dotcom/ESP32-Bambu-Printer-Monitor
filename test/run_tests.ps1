# Builds and runs the host tests (parser, state, events, gestures, formatting, message assembly ...).
# These need a HOST C++ compiler; the Arduino toolchain is a cross compiler and cannot run them.
#
# Any of these works:
#   -Compiler "g++"                       a MinGW / Linux / macOS g++ or clang++ on PATH
#   -Zig "C:\path\to\python.exe"          a Python that has the 'ziglang' package (pip install ziglang==0.15.1); used as `python -m ziglang c++`
#
# ArduinoJson 7 (header-only) is taken from -ArduinoJson (default: your Arduino libraries folder).
# -Sanitize stops at undefined behaviour and, on Linux and macOS, at invalid memory accesses.
#
# With CMake, test/CMakeLists.txt does the same and also renders the screens: see CONTRIBUTING.md.
param(
  [string]$Compiler = "",
  [string]$Zig = "",
  [string]$ArduinoJson = "$env:USERPROFILE\Documents\Arduino\libraries\ArduinoJson\src",
  [switch]$Sanitize
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$proj = Split-Path -Parent $root
$out = Join-Path $root "build"
New-Item -ItemType Directory -Force $out | Out-Null

$src = Get-ChildItem -Path $root -Filter "test_*.cpp" | ForEach-Object { $_.FullName }
# The modules without Arduino code. test/CMakeLists.txt has the same list.
$fw = "telemetry_parser.cpp", "printer_state.cpp", "printer_view.cpp", "notifications.cpp", "gesture.cpp", "msg_assembler.cpp", "pm_format.cpp",
      "pm_config.cpp", "conn_classify.cpp", "announce.cpp", "job_title.cpp" |
  ForEach-Object { Join-Path $proj "printer_monitor\$_" }

$flags = @("-std=c++17", "-Wall", "-Wextra", "-O1", "-g", "-DPM_NO_USER_CONFIG", "-I", $ArduinoJson)
if ($Sanitize) {
  if ($IsLinux -or $IsMacOS) { $flags += "-fsanitize=address,undefined" } else { $flags += "-fsanitize=undefined" }
  $flags += "-fno-sanitize-recover=undefined"           # without this a finding is only printed and the run still passes
}
$exe = Join-Path $out "pm_tests.exe"

$ErrorActionPreference = "Continue"      # compiler warnings go to stderr; do not treat them as terminating errors
if ($Zig) { & $Zig -I -m ziglang c++ @flags @src @fw -o $exe 2>&1 | ForEach-Object { "$_" } }
elseif ($Compiler) { & $Compiler @flags @src @fw -o $exe 2>&1 | ForEach-Object { "$_" } }
else { throw "Give -Compiler <g++|clang++> or -Zig <python.exe with ziglang>" }
if ($LASTEXITCODE -ne 0) { Write-Host "compile failed (exit $LASTEXITCODE)"; exit 2 }
Push-Location $root                      # the tests read fixtures/ relative to the test folder
& $exe
$code = $LASTEXITCODE
Pop-Location
exit $code
