#!/usr/bin/env bash
# Full local check of the firmware: unit tests, simulator scenario (screenshots
# in firmware/build/sim), web app packing, ESP32 build.
# Needs PlatformIO (pio), a host C++ compiler (gcc/MinGW) and Node 18+.
set -euo pipefail
cd "$(dirname "$0")/.."
echo "== web app → firmware/src/net/web_index.h"
node tools/web/build.mjs
cd firmware
echo "== unit tests (core)"
pio test -e test
echo "== simulator"
pio run -e sim
mkdir -p build/sim
./.pio/build/sim/program build/sim
echo "== ESP32 firmware"
pio run -e cyd
echo "All checks passed."
