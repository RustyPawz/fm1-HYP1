#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# RTM-8 host tests: the maths, the platform pieces kept from Felucca / X0X (by way of AMB-1), the drums, the bass, the
# sequencer and the engine (renders in build/acid/ and build/drums/), and the whole firmware app in the simulator
# (tests/scenarios/*.amb: the pattern, the pages, the sets, remote), with screenshots in build/scenarios/, and the
# browser emulator (web/emu) under Node.
#   tests/run_tests.sh
set -u
cd "$(dirname "$0")/.."
CC="${CC:-cc}"
FAIL=0
OUT=build/host
mkdir -p "$OUT" build/scenarios
run() {
    name="$1"; shift
    if "$@" > "$OUT/$name.log" 2>&1; then
        echo "  ok   $name"
    else
        echo "  FAIL $name (see $OUT/$name.log)"
        tail -15 "$OUT/$name.log" | sed 's/^/       /'
        FAIL=1
    fi
}
run fastmath sh -c "$CC -O2 -ffp-contract=off -Wall -Wextra -Werror -o $OUT/fastmath_test tests/host/fastmath_test.c -lm && $OUT/fastmath_test"
run encoder sh -c "$CC -O2 -w -Ifirmware/hal -o $OUT/encoder_test tests/host/encoder_test.c && $OUT/encoder_test"
run uac sh -c "$CC -O2 -w -Ifirmware/src -Ifirmware/hal -o $OUT/uac_test tests/host/uac_test.c -lm && $OUT/uac_test"
run trs sh -c "$CC -O2 -w -Ifirmware/src -Ifirmware/hal -o $OUT/trs_test tests/host/trs_test.c && $OUT/trs_test"
# the acid bass (ACD-1's): checks, and renders in build/acid/ to listen to
run acid sh -c "mkdir -p build/acid && $CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror     -Ifirmware/src/dsp -c -o $OUT/acid.o firmware/src/dsp/acid.c &&     $CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Werror -Ifirmware/src/dsp     -o $OUT/acid_test tests/host/acid_test.c firmware/src/dsp/acid.c -lm && $OUT/acid_test build/acid"
# RTM-8's drums: every lane and model, the closed hat closing the open, renders in build/drums/
run drums sh -c "mkdir -p build/drums && $CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror \
    -Ifirmware/src/dsp -c -o $OUT/drums.o firmware/src/dsp/drums.c && $CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra \
    -Werror -Ifirmware/src/dsp -o $OUT/drums_test tests/host/drums_test.c firmware/src/dsp/drums.c -lm && \
    $OUT/drums_test build/drums"
# RTM-8's sequencer and engine: steps, sub-steps, chance, accents, picks, the chain, mutes, fill, loop, shuffle,
# the clock in and out, MIDI, and the five factory sets (in build/drums/)
run rtm sh -c "$CC -O2 -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -Ifirmware/src/dsp -c -o $OUT/rtseq.o \
    firmware/src/dsp/rtseq.c && $CC -O2 -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -Ifirmware/src/dsp -c \
    -o $OUT/acd_dev.o firmware/src/dsp/acd.c && $CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Werror -DEN_HOST \
    -Ifirmware/src/dsp -o $OUT/rtm_test tests/host/rtm_test.c firmware/src/dsp/acd.c firmware/src/dsp/rtseq.c \
    firmware/src/dsp/acid.c firmware/src/dsp/drums.c -lm && $OUT/rtm_test build/drums"
run storage sh -c "$CC -O2 -o $OUT/storage_test tests/storage_test.c && $OUT/storage_test"
# the flash driver's wait for an erase / page program (never back to XIP while the part is busy), and the update
# handshake's identity: cut for M-UPGRADE 3.11, whole to the installers; a dev build's; the update loader's
run flash-wait sh -c "$CC -O1 -w -o $OUT/flash_wait_test tests/flash_wait_test.c && $OUT/flash_wait_test"
run ota-identity sh -c "$CC -std=c11 -O1 -w -o $OUT/ota_hs_long tests/ota_hs_test.c && $OUT/ota_hs_long && \
    $CC -std=c11 -O1 -w '-DTEST_ID=\"FM-1_700\"' -o $OUT/ota_hs_short tests/ota_hs_test.c && $OUT/ota_hs_short && \
    $CC -std=c11 -O1 -w -DFELUCCA_LOADER=1 -o $OUT/ota_hs_loader tests/ota_hs_test.c && $OUT/ota_hs_loader"
# the update path, against the firmware package (Felucca's tests; needs ./build.sh)
if [ -f build/amb.fwsc ]; then
    run ota-entry sh -c "$CC -o $OUT/ota_test tests/ota_test.c && $OUT/ota_test build/amb.fwsc"
    if [ -z "${AC79_SDK:-}" ]; then
        echo "  skip update-loader (needs AC79_SDK, as the build)"
    else
    run update-loader sh -c "head -c 100000 build/amb.bin > $OUT/old_app.bin && \
        python3 tools/fm1pkg_make.py $OUT/old_app.bin build/loader/ota.bin $OUT/old.fwsc >/dev/null && \
        $CC -o $OUT/ldr_test tests/ldr_test.c && $OUT/ldr_test $OUT/old.fwsc build/amb.fwsc"
    fi
    run installer python3 tests/install_test.py
else
    echo "  skip update-path tests (no build/amb.fwsc: run ./build.sh)"
fi
run host-build sh host/build_host.sh
if command -v node >/dev/null 2>&1 && { command -v wasm-ld >/dev/null 2>&1 || command -v zig >/dev/null 2>&1 ||         python -m ziglang version >/dev/null 2>&1; }; then
    run emu sh -c "sh web/emu/build_clang.sh >/dev/null && node tests/host/emu_test.mjs build/emu/amb.wasm"
else
    echo "  skip emu (needs node, and clang with wasm-ld or zig)"
fi
for s in tests/scenarios/*.amb; do
    n=$(basename "$s" .amb)
    mkdir -p "build/scenarios/$n"
    run "scenario-$n" build/host/amb_host "$s" "build/scenarios/$n"
done
[ $FAIL -eq 0 ] && echo "all tests passed" || echo "TESTS FAILED"
exit $FAIL
