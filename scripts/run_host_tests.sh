#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/.pio/host_tests"
mkdir -p "$OUT"
CC="${CC:-}"
if [[ -z "$CC" ]]; then
  if command -v gcc >/dev/null 2>&1; then
    CC=gcc
  elif command -v cc >/dev/null 2>&1; then
    CC=cc
  elif command -v clang >/dev/null 2>&1; then
    CC=clang
  else
    echo "No C compiler (gcc/cc/clang) found" >&2
    exit 1
  fi
fi
"$CC" -std=c11 -Wall -Wextra -O2 \
  -DHOST_TEST \
  -I"$ROOT/include" \
  -o "$OUT/test_host" \
  "$ROOT/test/host/test_host.c"
"$OUT/test_host"
