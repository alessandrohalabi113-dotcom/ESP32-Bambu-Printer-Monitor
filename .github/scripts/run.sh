#!/usr/bin/env bash
# Usage: run.sh <title> <command> [arguments...]
# Runs the command. If it fails, the lines that matter are repeated as an annotation, so that they can be read on the
# pull request without opening the log.
set -uo pipefail

title=$1
shift
log=$(mktemp)
"$@" 2>&1 | tee "$log"
code=${PIPESTATUS[0]}

if [ "$code" -ne 0 ]; then
  lines=$(grep -E 'error|FAIL|undefined reference|No such file' "$log" | head -n 25)
  [ -n "$lines" ] || lines=$(tail -n 25 "$log")
  lines=${lines//'%'/'%25'}
  lines=${lines//$'\r'/}
  lines=${lines//$'\n'/'%0A'}
  echo "::error title=$title::$lines"
fi
exit "$code"
