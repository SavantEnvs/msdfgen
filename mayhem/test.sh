#!/usr/bin/env bash
#
# mayhem/test.sh — known-answer functional tests for msdfgen (upstream ships no test suite).
# Runs the CLI that mayhem/build.sh built with normal flags (out/test/msdfgen) on fixed shape
# descriptions, an SVG, a system TrueType font and a committed variable font, and compares the
# reported metrics and generated distance fields against golden values. exit 0 = pass.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}


T="$SRC/out/test/msdfgen"
[ -x "$T" ] || { echo "missing $T — mayhem/build.sh must build it" >&2; emit_ctrf msdfgen-golden 0 1; exit 1; }
FIX="$SRC/mayhem/test"
FONT=/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf
W=$(mktemp -d "${TMPDIR:-/tmp}/msdfgen-test.XXXXXX")
trap 'rm -rf "$W"' EXIT
pass=0; fail=0
SQUARE='{ 0,0; 10,0; 10,10; 0,10; # }'

# check <name> <expected> <command...>: stdout of the command must equal <expected>.
check() {
  local name="$1" want="$2"; shift 2
  local got; got=$("$@" 2>/dev/null)
  if [ "$got" == "$want" ]; then pass=$((pass+1)); echo "PASS $name"
  else fail=$((fail+1)); echo "FAIL $name"; diff <(printf '%s\n' "$want") <(printf '%s\n' "$got") | head -20; fi
}
# check_file <name> <expected> <file>: the file's contents must equal <expected>.
check_file() {
  local got; got=$(cat "$3" 2>/dev/null)
  if [ "$got" == "$2" ]; then pass=$((pass+1)); echo "PASS $1"
  else fail=$((fail+1)); echo "FAIL $1"; diff <(printf '%s\n' "$2") <(printf '%s\n' "$got") | head -20; fi
}

check shapedesc-metrics $'Y-axis upward\nbounds = 0, 0, 10, 10\nrange -1 to 1' \
  "$T" metrics -defineshape '{ 0,0; 10,0; (5,5); 10,10; 0,10; # }'

check font-metrics $'Y-axis upward\nbounds = 0.25, 0, 21.625, 23.328125\nadvance = 21.890625\nrange -1 to 1' \
  "$T" metrics -legacyfontscaling -font "$FONT" 65

check varfont-wght100 $'Y-axis upward\nbounds = 0, 0, 0.27857142857142858, 0.70000000000000007\nadvance = 0.5\nrange -1 to 1' \
  "$T" metrics -emnormalize -varfont "$FIX/var.ttf?wght=100" 65

check varfont-wght900 $'Y-axis upward\nbounds = 0, 0, 0.31666666666666665, 0.70000000000000007\nadvance = 0.5\nrange -1 to 1' \
  "$T" metrics -emnormalize -varfont "$FIX/var.ttf?wght=900" 65

# A -varfont path that cannot be loaded must be rejected cleanly (upstream fix 7ff249b), on stderr.
check varfont-missing-file 'Failed to load font file.' bash -c '"$0" metrics -varfont "$1?wght=1" 65 2>&1' "$T" "$W/nonexistent.ttf"

check svg-metrics $'Y-axis downward\nview box = 0, 0, 100, 100\nbounds = 10, 5, 82.800000000000011, 85\nrange -1 to 1' \
  "$T" metrics -svg "$FIX/shapes.svg"

"$T" sdf -defineshape "$SQUARE" -size 8 8 -autoframe -pxrange 2 -format text -o "$W/sdf.txt" >/dev/null 2>&1
check_file sdf-square-8x8 '25 40 40 40 40 40 40 25
40 BF BF BF BF BF BF 40
40 BF FF FF FF FF BF 40
40 BF FF FF FF FF BF 40
40 BF FF FF FF FF BF 40
40 BF FF FF FF FF BF 40
40 BF BF BF BF BF BF 40
25 40 40 40 40 40 40 25' "$W/sdf.txt"

"$T" msdf -defineshape "$SQUARE" -size 4 4 -autoframe -format text -o "$W/msdf.txt" >/dev/null 2>&1
check_file msdf-square-4x4 '40 40 40 40 BF 40 40 BF 40 40 40 40
40 40 BF BF BF BF BF BF BF 40 40 BF
40 40 BF BF BF BF BF BF BF 40 40 BF
40 40 40 BF 40 40 BF 40 40 40 40 40' "$W/msdf.txt"

# -exportshape round trip: the exported description must reload with the same bounds.
"$T" metrics -font "$FONT" 65 -legacyfontscaling -exportshape "$W/A.txt" >/dev/null 2>&1
check exportshape-roundtrip $'Y-axis upward\nbounds = 0.25, 0, 21.625, 23.328125\nrange -1 to 1' \
  "$T" metrics -shapedesc "$W/A.txt"

emit_ctrf msdfgen-golden "$pass" "$fail"
