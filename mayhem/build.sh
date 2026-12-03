#!/usr/bin/env bash
#
# mayhem/build.sh — build msdfgen's fuzz harnesses and the functional-test CLI.
#
#  1. upstream's CMake build (core + ext + standalone CLI) with $SANITIZER_FLAGS $DEBUG_FLAGS → out/fuzz
#  2. four libFuzzer harnesses (+ -standalone reproducers) linked against those sanitized libraries
#  3. upstream's CMake build again with NORMAL flags → out/test/msdfgen (the CLI mayhem/test.sh runs)
#
# Build directories live under out/, which upstream's .gitignore covers. Dependencies (FreeType,
# tinyxml2, libpng) are apt -dev packages baked into the image, so a re-run is offline-safe.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${STANDALONE_FUZZ_MAIN:=/opt/mayhem/StandaloneFuzzTargetMain.c}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export CC CXX

cd "$SRC"

CMAKE_OPTS=(-G Ninja -DMSDFGEN_USE_VCPKG=OFF -DMSDFGEN_USE_SKIA=OFF -DMSDFGEN_BUILD_STANDALONE=ON
            -DMSDFGEN_INSTALL=OFF -DBUILD_SHARED_LIBS=OFF -DCMAKE_BUILD_TYPE=
            -DCMAKE_EXPORT_COMPILE_COMMANDS=ON)

# 1) Sanitized + instrumented project build (the fuzzed code). -fsanitize=fuzzer-no-link gives
#    the library objects SanitizerCoverage so libFuzzer/Mayhem see edges inside msdfgen itself.
FUZZ_CFLAGS="-O1 $SANITIZER_FLAGS -fsanitize=fuzzer-no-link $DEBUG_FLAGS"
cmake -S . -B out/fuzz "${CMAKE_OPTS[@]}" \
      -DCMAKE_CXX_FLAGS="$FUZZ_CFLAGS" -DCMAKE_EXE_LINKER_FLAGS="$SANITIZER_FLAGS"
cmake --build out/fuzz -j"$MAYHEM_JOBS"

CORE=out/fuzz/libmsdfgen-core.a
EXT=out/fuzz/libmsdfgen-ext.a
DEFS=(-DMSDFGEN_PUBLIC= -DMSDFGEN_EXT_PUBLIC= -DMSDFGEN_USE_CPP11 -DMSDFGEN_EXTENSIONS
      -DMSDFGEN_USE_TINYXML2 -DMSDFGEN_USE_LIBPNG)
INCS=(-I"$SRC" -I"$SRC/mayhem/harnesses" $(pkg-config --cflags freetype2))
LIBS=($(pkg-config --libs freetype2) -ltinyxml2 -lpng -lz -lm)

# main.cpp's own compile definitions (version macros etc.) as CMake computed them, for the CLI harness.
MAIN_DEFS=$(python3 - out/fuzz/compile_commands.json <<'PY'
import json, shlex, sys
for e in json.load(open(sys.argv[1])):
    if e["file"].endswith("/main.cpp"):
        args = shlex.split(e["command"])
        print(" ".join(shlex.quote(a) for a in args if a.startswith("-D")))
        break
PY
)

mkdir -p out/harness
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o out/harness/lsan_off.o
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o out/harness/standalone_main.o
eval "$CXX $FUZZ_CFLAGS $MAIN_DEFS -Dmain=msdfgen_main ${INCS[*]} -c main.cpp -o out/harness/msdfgen_main.o"

for h in fuzz_shapedesc fuzz_svg fuzz_font fuzz_cli_varfont; do
  extra=()
  [ "$h" = fuzz_cli_varfont ] && extra=(out/harness/msdfgen_main.o)
  $CXX $FUZZ_CFLAGS "${DEFS[@]}" "${INCS[@]}" -c "mayhem/harnesses/$h.cpp" -o "out/harness/$h.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "out/harness/$h.o" "${extra[@]}" \
      out/harness/lsan_off.o "$EXT" "$CORE" "${LIBS[@]}" -o "/mayhem/$h"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS out/harness/standalone_main.o "out/harness/$h.o" "${extra[@]}" \
      out/harness/lsan_off.o "$EXT" "$CORE" "${LIBS[@]}" -o "/mayhem/$h-standalone"
done

# 3) Functional-test build: the stock CLI with the project's normal flags.
cmake -S . -B out/test "${CMAKE_OPTS[@]}" -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_FLAGS="$COVERAGE_FLAGS" -DCMAKE_EXE_LINKER_FLAGS="$COVERAGE_FLAGS"
cmake --build out/test -j"$MAYHEM_JOBS" --target msdfgen
