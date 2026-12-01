#!/usr/bin/env bash
#
# mayhem/build.sh — build this repo's fuzz harness(es). EDIT per repo.
#
# Runs inside the commit image (mayhem/Dockerfile) as `mayhem` in /mayhem. The base image
# (ghcr.io/savantenvs/base) already exports the build contract — use these, don't redefine:
#   CC, CXX             stock clang / clang++
#   LIB_FUZZING_ENGINE  -fsanitize=fuzzer   (link into each harness that has a LLVMFuzzer entry)
#   SANITIZER_FLAGS     -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
#                       (ASan + UBSan, both set to HALT — so Mayhem catches memory AND UB defects)
#   DEBUG_FLAGS         -g -gdwarf-3   (DWARF debug info — always on for fuzz/standalone builds,
#                       independent of the sanitizer off-switch; DWARF version must be < 4)
#   RUST_DEBUG_FLAGS    -C debuginfo=2 -C force-frame-pointers=yes -C llvm-args=-gdwarf-3
#                       (thread through RUSTFLAGS on every cargo-fuzz build)
#   GO_DEBUG_FLAGS      -gcflags=all=-N -l
#                       (thread through go build / go-fuzz-build so the linked ELF keeps symbols)
#   SRC                 /mayhem (the repo source)
#
# Contract: build EVERYTHING here — one runnable binary per fuzz harness, AND the project's test
# suite (so mayhem/test.sh only has to RUN it, never compile). Keep it ADDITIVE (build upstream as
# upstream documents; don't edit upstream files). IMPORTANT: build the PROJECT ITSELF with
# $SANITIZER_FLAGS and $DEBUG_FLAGS (not just the harness) so the fuzzed code is instrumented
# AND carries DWARF < 4 symbols — otherwise ASan/UBSan only see the harness, not the library
# you're trying to find bugs in, and backtraces won't resolve project source lines. Build the TEST
# suite with the project's NORMAL flags (a clean, independent build) so test.sh stays an honest
# functional oracle and won't false-fail on benign UB. Leave the test binary/runner where test.sh
# expects it.
set -euo pipefail

# clang rejects SOURCE_DATE_EPOCH='' (empty) — it must be unset or a valid integer.
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

# Build knobs come from the ENVIRONMENT (overridable), with sane defaults — no if-statements,
# just parameter-expansion fallbacks. Default sanitizers are the base's ASan+UBSan (halting); override
# per build via the Dockerfile's `--build-arg SANITIZER_FLAGS="..."`.
# NB: SANITIZER_FLAGS uses `=` (no colon) on purpose — `=` only fills when the var is UNSET, so an
# explicit EMPTY value (`--build-arg SANITIZER_FLAGS=`) is honored and builds with NO sanitizers
# (useful when you want the program's natural crash / full backtrace, not an ASan report). The other
# knobs use `:=` (default on empty too). MAYHEM_JOBS sets build parallelism (falls back to nproc).
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
# DEBUG_FLAGS carries DWARF debug info INDEPENDENTLY of the sanitizer off-switch (so an empty
# SANITIZER_FLAGS still yields DWARF symbols). DWARF MUST be < 4 (Mayhem triage can't read >=4); clang-19's
# plain `-g` emits DWARF-5, so `-gdwarf-3` is explicit. Apply $DEBUG_FLAGS to the fuzz/harness/standalone
# builds (NOT the test/oracle build). Rust/Go carry the same intent via their language flags below.
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${RUST_DEBUG_FLAGS:=-C debuginfo=2 -C force-frame-pointers=yes -C llvm-args=-gdwarf-3}"
: "${GO_DEBUG_FLAGS:=-gcflags=all=-N -l}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
# COVERAGE_FLAGS: empty by default → no effect on the normal oracle build. Set it via the Dockerfile's
# `--build-arg COVERAGE_FLAGS="-fprofile-instr-generate -fcoverage-mapping"` to instrument the TEST
# build for source-coverage measurement (how much of the project the test suite actually exercises —
# a quality signal for the oracle; complements the anti-reward-hack sabotage check). APPEND it to the
# test build's compile+link flags in step 3 (NOT the fuzz build); after `test.sh` runs, merge with
# `llvm-profdata` and report with `llvm-cov`. Empty value is honored (`=`, not `:=`).
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS RUST_DEBUG_FLAGS GO_DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"

# Upstream's CMake files target the board (cortex-a9/NEON, an INSTALL_DIR of prebuilt libs, a
# hardcoded gcc), so the parsing libraries are compiled here directly from their sources for x86,
# without -DARCH_ARM (each NEON path has a portable C fallback). Object files go to mayhem/out/
# (gitignored), binaries to /mayhem/.
OUT="$SRC/mayhem/out"
mkdir -p "$OUT/fuzz" "$OUT/test"
SM="$SRC/apps-tools/streaming_manager/src/common_lib"
API="$SRC/rp-api"
XML="$API/api-250-12/src/xml"
JSON_INC="-I/usr/include/jsoncpp"
# Upstream builds with gcc, which only warns on the narrowing in can_decoder.cpp; clang errors.
CXXSTD="-std=c++20 -Wno-c++11-narrowing"
shopt -s inherit_errexit

LA_INC="-I$API/api-la/src -I$API/api/include -I$API/api/include/common $JSON_INC"
SM_INC="-I$SM -I$SM/tdms_lib -I$SM/wav_lib $JSON_INC"
XML_INC="-I$XML"

LA_SRCS="$API/api-la/src/decoders/can_decoder.cpp $API/api-la/src/decoders/can_settings.cpp
         $API/api-la/src/decoders/i2c_decoder.cpp $API/api-la/src/decoders/i2c_settings.cpp
         $API/api-la/src/decoders/spi_decoder.cpp $API/api-la/src/decoders/spi_settings.cpp
         $API/api-la/src/decoders/uart_decoder.cpp $API/api-la/src/decoders/uart_settings.cpp
         $API/api-la/src/bit_decoder/bit_decoder_one_line_rle.cpp"
TDMS_SRCS="$SM/tdms_lib/binary_stream.cpp $SM/tdms_lib/data_type.cpp $SM/tdms_lib/file.cpp
           $SM/tdms_lib/reader.cpp $SM/tdms_lib/writer.cpp"
WAV_SRCS="$SM/wav_lib/wav_reader.cpp $SM/wav_lib/wav_writer.cpp"
SET_SRCS="$SM/settings_lib/stream_settings.cpp $SM/logger_lib/file_logger.cpp
          $SM/data_lib/network_header.cpp $SM/data_lib/buffer.cpp $SM/data_lib/neon_asm.cpp
          $SM/data_lib/buffers_pack.cpp"
XML_SRCS="$(ls "$XML"/*.cpp)"
# api-arb + the board-profile tables it queries for the DAC channel count (no EEPROM on the host:
# the *OrDefault getters fall back to the default profile).
ARB_INC="-I$API/api-arb/src -I$API/api/include -I$API/api/include/common -I$API/api-hw-profiles/include -I$API/api-hw-profiles/src"
# Oscilloscope view decimator (api-app). It includes "math/rp_interpolation.h", the layout upstream
# installs api-dsp's headers in; recreate that layout under the gitignored out/ dir.
mkdir -p "$OUT/inc/math"
cp -f "$API"/api-dsp/src/*.h "$OUT/inc/math/"
OSC_INC="-I$OUT/inc -I$API/api-app/src -I$API/api-app/src/osciloscope_logic -I$API/api/include -I$API/api/include/common -I$API/api-hw-calib/include -I$API/api-hw-profiles/include -Wno-non-c-typedef-for-linkage"
OSC_SRCS="$API/api-app/src/osciloscope_logic/data_decimator.cpp $SRC/mayhem/harnesses/rp_app_stub.cc"
# Calibration EEPROM decoder (api-hw-calib). The board model normally comes from api-hw-profiles'
# EEPROM read, which the container lacks; mayhem/harnesses/calib_board_stub.cc mocks that read.
CAL_INC="-I$API/api-hw-calib/include -I$API/api-hw-calib/src -I$API/api-hw-profiles/include -I$API/api/include -I$API/api/include/common"
CAL_SRCS="$API/api-hw-calib/src/calib.cpp $API/api-hw-calib/src/calib_universal.cpp $API/api-hw-calib/src/calib_common.cpp
          $API/api-hw-calib/src/rp_hw_calib.cpp $SRC/mayhem/harnesses/calib_board_stub.cc"
ARB_SRCS="$API/api-arb/src/rp_arb.cpp $API/api-arb/src/rp_coe.cpp $(ls "$API"/api-hw-profiles/src/*.cpp)"

# compile_lib <outdir> <flags> <includes> <srcs...>: one object per source, echoed for linking.
compile_lib() {
  local od="$1" flags="$2" inc="$3"; shift 3
  local objs="" s o
  for s in $@; do
    o="$od/$(echo "${s#$SRC/}" | tr '/' '_').o"
    $CXX $CXXSTD $flags $inc -c "$s" -o "$o" >&2
    objs="$objs $o"
  done
  echo "$objs"
}

# 1) The project's parsing code, instrumented (ASan+UBSan, DWARF 3) for the fuzzers.
# -fsanitize=fuzzer-no-link: SanCov edge instrumentation on the project objects (the engine itself is
# linked only into the fuzzer binaries via $LIB_FUZZING_ENGINE).
FZ="$SANITIZER_FLAGS $DEBUG_FLAGS -O1 -fsanitize=fuzzer-no-link"
LA_O=$(compile_lib "$OUT/fuzz" "$FZ" "$LA_INC" $LA_SRCS)
TDMS_O=$(compile_lib "$OUT/fuzz" "$FZ" "$SM_INC" $TDMS_SRCS)
WAV_O=$(compile_lib "$OUT/fuzz" "$FZ" "$SM_INC" $WAV_SRCS)
SET_O=$(compile_lib "$OUT/fuzz" "$FZ" "$SM_INC" $SET_SRCS)
XML_O=$(compile_lib "$OUT/fuzz" "$FZ" "$XML_INC" $XML_SRCS)
ARB_O=$(compile_lib "$OUT/fuzz" "$FZ" "$ARB_INC" $ARB_SRCS "$SRC/mayhem/harnesses/rp_hw_stub.cc")
OSC_O=$(compile_lib "$OUT/fuzz" "$FZ" "$OSC_INC" $OSC_SRCS)
CAL_O=$(compile_lib "$OUT/fuzz" "$FZ" "$CAL_INC" $CAL_SRCS)

$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$OUT/fuzz/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/fuzz/standalone_main.o"

# 2) Each harness twice: libFuzzer binary + run-once standalone reproducer.
build_harness() {
  local name="$1" inc="$2" objs="$3" libs="$4"
  local h="$SRC/mayhem/harnesses/${name}.cc"
  $CXX $CXXSTD $FZ $inc -I"$SRC/mayhem/harnesses" -c "$h" -o "$OUT/fuzz/${name}.o"
  $CXX $FZ $LIB_FUZZING_ENGINE "$OUT/fuzz/${name}.o" $objs "$OUT/fuzz/lsan_off.o" $libs -lm -o "/mayhem/${name}"
  $CXX $FZ "$OUT/fuzz/${name}.o" "$OUT/fuzz/standalone_main.o" $objs "$OUT/fuzz/lsan_off.o" $libs -lm -o "/mayhem/${name}-standalone"
}
build_harness la_decoder_fuzzer "$LA_INC" "$LA_O" "-ljsoncpp"
build_harness tdms_reader_fuzzer "$SM_INC" "$TDMS_O" ""
build_harness wav_reader_fuzzer "$SM_INC" "$WAV_O" ""
build_harness stream_settings_fuzzer "$SM_INC" "$SET_O" "-ljsoncpp"
build_harness xml_parser_fuzzer "$XML_INC" "$XML_O" ""
build_harness arb_file_fuzzer "$ARB_INC" "$ARB_O" ""
build_harness osc_decimator_fuzzer "$OSC_INC" "$OSC_O" ""
build_harness calib_eeprom_fuzzer "$CAL_INC" "$CAL_O" ""

# 3) The functional self-test, with normal flags (no sanitizers), for mayhem/test.sh.
TF="-O1 $COVERAGE_FLAGS"
T_LA=$(compile_lib "$OUT/test" "$TF" "$LA_INC" $LA_SRCS)
T_TDMS=$(compile_lib "$OUT/test" "$TF" "$SM_INC" $TDMS_SRCS)
T_WAV=$(compile_lib "$OUT/test" "$TF" "$SM_INC" $WAV_SRCS)
T_SET=$(compile_lib "$OUT/test" "$TF" "$SM_INC" $SET_SRCS)
T_XML=$(compile_lib "$OUT/test" "$TF" "$XML_INC" $XML_SRCS)
T_ARB=$(compile_lib "$OUT/test" "$TF" "$ARB_INC" $ARB_SRCS "$SRC/mayhem/harnesses/rp_hw_stub.cc")
T_OSC=$(compile_lib "$OUT/test" "$TF" "$OSC_INC" $OSC_SRCS)
T_CAL=$(compile_lib "$OUT/test" "$TF" "$CAL_INC" $CAL_SRCS)
$CXX $CXXSTD $TF $LA_INC $XML_INC -I$SM/tdms_lib -I$SM/wav_lib $ARB_INC -c "$SRC/mayhem/selftest.cc" -o "$OUT/test/selftest.o"
$CXX $CXXSTD $TF $SM_INC -c "$SRC/mayhem/selftest_settings.cc" -o "$OUT/test/selftest_settings.o"
$CXX $CXXSTD $TF $OSC_INC -c "$SRC/mayhem/selftest_decimator.cc" -o "$OUT/test/selftest_decimator.o"
$CXX $TF "$OUT/test/selftest.o" "$OUT/test/selftest_settings.o" "$OUT/test/selftest_decimator.o" $T_LA $T_TDMS $T_WAV $T_SET $T_XML $T_ARB $T_OSC \
  -ljsoncpp -lm -o /mayhem/rp_selftest
# The calibration checks link the board-identity mock instead of api-hw-profiles: a second runner.
$CXX $CXXSTD $TF $CAL_INC -c "$SRC/mayhem/selftest_calib.cc" -o "$OUT/test/selftest_calib.o"
$CXX $TF "$OUT/test/selftest_calib.o" $T_CAL -lm -o /mayhem/rp_selftest_calib
