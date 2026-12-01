#!/usr/bin/env bash
# Build freestanding ARM64 static hid-keychaind binary (loopback 127.0.0.1:8787)
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
CLANG="${CLANG:-clang}"
LLD="${LLD:-ld.lld}"

"$CLANG" --target=aarch64-linux-gnu -O2 -Wall -Wextra -nostdlib -static -fuse-ld="$LLD" \
  -o "$SCRIPT_DIR/hid-keychaind" "$SCRIPT_DIR/hid-keychaind.c"

ls -lh "$SCRIPT_DIR/hid-keychaind"
file "$SCRIPT_DIR/hid-keychaind"
