#!/usr/bin/env bash
set -euo pipefail
IN="$1"
OUT="$2"
{
  echo "#pragma once"
  echo "#include <stdint.h>"
  echo "static const uint8_t tri_gsh_data[] __attribute__((aligned(64))) = {"
  od -An -tx1 -v "$IN" | tr -s ' \t\r\n' '\n' | sed '/^$/d; s/^/  0x/; s/$/,/'
  echo "};"
  echo "static const uint32_t tri_gsh_size = (uint32_t)sizeof(tri_gsh_data);"
} > "$OUT"
