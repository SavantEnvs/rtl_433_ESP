#!/usr/bin/env bash
#
# mayhem/test.sh — RUN this repo's OWN functional test suite (already built by mayhem/build.sh).
# exit 0 = pass. EDIT per repo. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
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

# Two suites, both built by mayhem/build.sh with normal flags:
#  1. upstream's host unit test test/capture_utils_test.cpp (assert()s on the capture helpers);
#  2. known-answer decodes: every vector in mayhem/tests/vectors.tsv goes through rtl_decode
#     (pulse train -> run_ook_demods, or bit code -> pulse_slicer_string on the named decoder) and
#     the first JSON message must equal the expected one byte for byte.
B="$SRC/mayhem/build/bin"
for f in "$B/rtl_decode" "$B/capture_utils_test"; do
  [ -x "$f" ] || { echo "test.sh: $f missing — run mayhem/build.sh first" >&2; emit_ctrf "rtl_433_ESP-known-answer" 0 1; exit 1; }
done
passed=0 failed=0
if "$B/capture_utils_test"; then passed=$((passed + 1)); else echo "FAIL capture_utils_test"; failed=$((failed + 1)); fi

tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
"$B/rtl_decode" <<<"LIST" > "$tmp/list" || true
# build the driver input, one command per vector, and remember the expected message
: > "$tmp/in"; : > "$tmp/exp"
while IFS=$'\t' read -r kind dec input expected; do
  case "$kind" in ''|'#'*) continue ;; esac
  if [ "$kind" = CODE ]; then
    idx=$(awk -v n="$dec" '$1 == "DEV" && substr($0, length($1 " " $2 " ") + 1) == n { print $2; exit }' "$tmp/list")
    [ -n "$idx" ] || idx=999999   # decoder not registered -> the vector fails below
    printf 'CODE %s %s\n' "$idx" "$input" >> "$tmp/in"
  else
    printf '%s %s\n' "$kind" "$input" >> "$tmp/in"
  fi
  printf '%s\t%s\n' "$dec" "$expected" >> "$tmp/exp"
done < "$SRC/mayhem/tests/vectors.tsv"
"$B/rtl_decode" < "$tmp/in" > "$tmp/out" || true
# first MSG before each EVENTS line, one line per vector
awk '/^MSG /{ if (!m) m = substr($0, 5); next } /^EVENTS /{ print (m ? m : "<no message>"); m = "" }' "$tmp/out" > "$tmp/got"
n=$(wc -l < "$tmp/exp")
for i in $(seq 1 "$n"); do
  exp=$(sed -n "${i}p" "$tmp/exp" | cut -f2-)
  got=$(sed -n "${i}p" "$tmp/got")
  if [ -n "$got" ] && [ "$got" = "$exp" ]; then
    passed=$((passed + 1))
  else
    failed=$((failed + 1))
    echo "FAIL vector $i ($(sed -n "${i}p" "$tmp/exp" | cut -f1)): expected $exp, got ${got:-<nothing>}"
  fi
done
echo "known-answer: $passed passed, $failed failed"
emit_ctrf "rtl_433_ESP-known-answer" "$passed" "$failed"
