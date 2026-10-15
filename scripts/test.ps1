# Testes de PC (host) no Windows. Requer gcc, cmake e ninja no PATH (ex.: MSYS2 UCRT64).
param([switch]$Sanitize)
$ErrorActionPreference = "Stop"
Set-Location (Join-Path $PSScriptRoot "..")
cmake -S tests -B build-host -G Ninja
cmake --build build-host
ctest --test-dir build-host --output-on-failure
