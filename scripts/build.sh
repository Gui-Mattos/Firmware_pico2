#!/usr/bin/env bash
# Firmware para a Pico 2 pela linha de comando. No dia a dia use a extensão Raspberry Pi Pico no VS Code.
# Requer PICO_SDK_PATH (SDK 2.x) e arm-none-eabi-gcc no PATH.
set -euo pipefail
cd "$(dirname "$0")/.."
: "${PICO_SDK_PATH:?defina PICO_SDK_PATH}"
cmake -S . -B build -G Ninja -DPICO_BOARD=pico2
cmake --build build
echo "UF2: build/tracao_fw.uf2"
