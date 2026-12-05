#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# ACD-1 in the browser, without Emscripten: clang (wasm32 target) and wasm-ld, or zig cc (its own wasm linker),
# with the few libc pieces the code uses supplied by web/emu/shim. Same output as web/emu/build.sh.
#   [WASM_CC="zig cc"] web/emu/build_clang.sh  ->  build/emu/{index.html, worklet.js, amb.wasm}
set -e
cd "$(dirname "$0")/../.."
mkdir -p build/gen build/emu
[ -f build/gen/felucca_font.h ] || python3 tools/gen_font.py build/gen/felucca_font.h >/dev/null
if [ -z "${WASM_CC:-}" ]; then
    if command -v clang >/dev/null 2>&1 && command -v wasm-ld >/dev/null 2>&1; then WASM_CC=clang
    elif command -v zig >/dev/null 2>&1; then WASM_CC="zig cc"
    elif python -m ziglang version >/dev/null 2>&1; then WASM_CC="python -m ziglang cc"
    else echo "emu: needs clang with wasm-ld, or zig" >&2; exit 1; fi
fi
case "$WASM_CC" in
    *zig*) TARGET="-target wasm32-freestanding" ;;
    *) TARGET="--target=wasm32" ;;
esac
$WASM_CC $TARGET -O2 -ffp-contract=off -std=gnu99 -nostdlib -ffreestanding -w \
    -DEN_HOST -DEN_WEB "-DEN_VERSION=\"$(printf %s "${EN_VERSION:-DEV}" | tr a-z A-Z)\"" \
    -Iweb/emu/shim -Ifirmware/src -Ifirmware/src/dsp -Ibuild/gen \
    -Wl,--no-entry -Wl,--export-dynamic -Wl,--initial-memory=33554432 -Wl,-z,stack-size=1048576 \
    -o build/emu/amb.wasm web/emu/amb_web.c firmware/src/dsp/acd.c firmware/src/dsp/acdseq.c firmware/src/dsp/acid.c \
    firmware/src/dsp/lead.c firmware/src/dsp/pad.c web/emu/shim/libc.c
cp web/emu/index.html web/emu/worklet.js build/emu/
echo "emu: build/emu ($(wc -c < build/emu/amb.wasm) B wasm, $WASM_CC)"
