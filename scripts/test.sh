#!/usr/bin/env bash
# Testes de PC (host). Uso: scripts/test.sh [sanitize]
set -euo pipefail
cd "$(dirname "$0")/.."
SAN=OFF; [ "${1:-}" = "sanitize" ] && SAN=ON
cmake -S tests -B build-host -G Ninja -DTRACAO_SANITIZE=$SAN
cmake --build build-host
ctest --test-dir build-host --output-on-failure
