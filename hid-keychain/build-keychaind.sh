#!/usr/bin/env bash
# Build freestanding ARM64 static hid-keychaind binary (loopback 127.0.0.1:8787)
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
CLANG="${CLANG:-clang}"
LLD="${LLD:-lld}"
export PATH="$(dirname "$CLANG"):$PATH"

"$CLANG" --target=aarch64-linux-gnu -O2 -Wall -Wextra -nostdlib -static -fuse-ld="$LLD" \
  -o "$SCRIPT_DIR/hid-keychaind" "$SCRIPT_DIR/hid-keychaind.c"
command -v llvm-strip >/dev/null 2>&1 && llvm-strip "$SCRIPT_DIR/hid-keychaind" || true

ls -lh "$SCRIPT_DIR/hid-keychaind"
file "$SCRIPT_DIR/hid-keychaind"
