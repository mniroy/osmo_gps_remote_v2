#!/bin/bash
# Build script for Osmo GPS Remote — ESP32-C3 Super Mini
# Uses PlatformIO's ESP-IDF installation

set -e

IDF_PATH="/Users/royyanwicaksono/.platformio/packages/framework-espidf"
IDF_PYTHON="/Users/royyanwicaksono/.platformio/penv/bin/python3"
TOOLCHAIN_BIN="/Users/royyanwicaksono/.espressif/tools/riscv32-esp-elf/esp-14.2.0_20260121/riscv32-esp-elf/bin"
CMAKE_BIN="/Users/royyanwicaksono/.platformio/packages/tool-cmake/bin"
NINJA_BIN="/Users/royyanwicaksono/.platformio/packages/tool-ninja"

export IDF_PATH
export IDF_TOOLS_PATH="/Users/royyanwicaksono/.platformio"
export IDF_PYTHON_ENV_PATH="/Users/royyanwicaksono/.platformio/penv"
export PYTHONPATH="/Users/royyanwicaksono/.platformio/penv/lib/python3.14/site-packages:${PYTHONPATH}"
export PATH="${TOOLCHAIN_BIN}:${CMAKE_BIN}:${NINJA_BIN}:${PATH}"

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
ACTION="${1:-build}"

echo "=== Osmo GPS Remote — ESP32-C3 Super Mini ==="
echo "IDF_PATH: $IDF_PATH"
echo "Target: esp32c3"
echo "Action: $ACTION"
echo ""

$IDF_PYTHON "$IDF_PATH/tools/idf.py" \
    -C "$SCRIPT_DIR" \
    -DIDF_TARGET=esp32c3 \
    "$@"
