#!/usr/bin/env bash
# Full local check: PC bridge tests, firmware unit tests, simulator scenario (screenshots
# in firmware/build/sim), web app packing, ESP32 build.
# Needs PlatformIO (pio), a host C++ compiler (gcc/MinGW) and Node 22.4+.
set -euo pipefail
cd "$(dirname "$0")/.."
echo "== web app → firmware/src/net/web_index.h"
node tools/web/build.mjs
[ -d tools/web/node_modules ] || (cd tools/web && npm install --no-audit --no-fund >/dev/null)
node tools/web/test.mjs
echo "== PC bridge (bridge/)"
(cd bridge && { [ -d node_modules ] || npm install --no-audit --no-fund >/dev/null; } && npm test --silent)
cd firmware
echo "== unit tests (core)"
pio test -e test
echo "== simulator"
pio run -e sim
mkdir -p build/sim
./.pio/build/sim/program build/sim
echo "== monkey test (5000 random actions)"
./.pio/build/sim/program build/sim --monkey 5000 1
echo "== ESP32 firmware"
pio run -e cyd
cd ..
QEMU_BIN="${QEMU:-D:/tools/qemu/qemu/bin/qemu-system-xtensa.exe}"
if [ -x "$QEMU_BIN" ] || command -v qemu-system-xtensa >/dev/null 2>&1; then
  echo "== real firmware in QEMU (env:qemu)"
  node tools/qemu-test.mjs
else
  echo "== QEMU not found — skipping the emulator test (see firmware/README.md)"
fi
echo "All checks passed."
