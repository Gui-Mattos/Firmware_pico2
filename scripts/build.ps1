# Firmware para a Pico 2 pela linha de comando. No dia a dia use a extensão Raspberry Pi Pico no VS Code,
# que instala e configura SDK, toolchain, Ninja e picotool.
# Requer a variável PICO_SDK_PATH (SDK 2.x) e arm-none-eabi-gcc no PATH.
$ErrorActionPreference = "Stop"
Set-Location (Join-Path $PSScriptRoot "..")
if (-not $env:PICO_SDK_PATH) { throw "defina PICO_SDK_PATH" }
cmake -S . -B build -G Ninja -DPICO_BOARD=pico2
cmake --build build
Write-Host "UF2: build/tracao_fw.uf2"
