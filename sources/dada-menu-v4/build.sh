#!/bin/bash
# Build loader-dada-menu.efi (AArch64 UEFI application) for dada-menu-v4.
# Uses the hakios-uefi Docker image when available (same toolchain as the upstream xnuloader),
# or a local Apple clang + lld-link on macOS (Xcode command line tools).
#
# Output: loader-dada-menu.efi (132,608 B in the wip35i build; SHA-256 7bd73996…)
set -euo pipefail
DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
CFLAGS="--target=aarch64-unknown-windows -ffreestanding -fno-builtin -fno-stack-protector \
  -fshort-wchar -mgeneral-regs-only -O1 -Wall -Wextra -Wno-unused-parameter \
  -DPAYLOAD_BASE=0xA8000000ULL -DPAYLOAD_MAX_SIZE=0x10000000ULL"
LDFLAGS="/subsystem:efi_application /entry:efi_main /nodefaultlib /base:0xA1000000"

if command -v docker >/dev/null 2>&1; then
  docker run --rm -v "$DIR:/work" -w /work hakios-uefi:latest bash -c "
    clang $CFLAGS -c loader.c -o loader.obj &&
    lld-link $LDFLAGS /out:loader-dada-menu.efi loader.obj"
else
  # Local clang/lld-link (Xcode CLT): lld-link is named ld64.lld or lld-link depending on install.
  LDLLD=$(command -v lld-link || command -v ld64.lld || true)
  [ -n "$LDLLD" ] || { echo "lld-link not found; install LLVM or use the hakios-uefi Docker image" >&2; exit 1; }
  clang $CFLAGS -c loader.c -o loader.obj
  "$LDLLD" $LDFLAGS /out:loader-dada-menu.efi loader.obj
fi
ls -l loader-dada-menu.efi
shasum -a 256 loader-dada-menu.efi
