#!/usr/bin/env bash
# tests/fuzz/run_all.sh -- run every built fuzz target for a fixed time, several at once.
#
# usage: tests/fuzz/run_all.sh [seconds-per-target] [parallel] [work-dir]     (default 60, 4, build/fuzz-run)
#
# Run after `cmake --build build/cmake-debug-fuzz -t fuzz` (tests/fuzz/README.md). In <work-dir>:
#   corpus/<name>/   the inputs kept so far; read at the start and grown, so a later run goes on from them
#   crashes/         <name>-crash-<sha1>, <name>-oom-..., <name>-timeout-... : replay with `fuzz_<name> <file>`
#   logs/<name>.log  the target's output
# Exit 1 when a target reported anything, or when any tests/fuzz/*_fuzz.cpp is not built.
set -u
SECS="${1:-60}"
PAR="${2:-4}"
WORK="${3:-build/fuzz-run}"
BIN="${FUZZ_BIN:-build/cmake-debug-fuzz/fuzz}"

mapfile -t TARGETS < <(find "$BIN" -maxdepth 1 -type f -name 'fuzz_*' -perm -u+x 2>/dev/null | sort)
HERE="$(cd "$(dirname "$0")" && pwd)"
WANT="$(find "$HERE" -maxdepth 1 -name '*_fuzz.cpp' | wc -l)"
if [ "${#TARGETS[@]}" -ne "$WANT" ]; then
  echo "${#TARGETS[@]} of $WANT fuzz targets are built in $BIN (cmake --build <dir> -t fuzz)" >&2
  exit 1
fi
export ASAN_OPTIONS="${ASAN_OPTIONS:-allocator_may_return_null=1}"
export UBSAN_OPTIONS="${UBSAN_OPTIONS:-print_stacktrace=1}"
mkdir -p "$WORK/corpus" "$WORK/crashes" "$WORK/logs"
rm -f "$WORK"/logs/*.rc

run_one() { # <target> <seconds> <work-dir>
  local name
  name="$(basename "$1")"
  name="${name#fuzz_}"
  mkdir -p "$3/corpus/$name"
  local limit="-max_total_time=$2"
  # One run only, which shows that the target still builds and starts:
  #   text_codec3, string_serialize2  repro targets, not fuzz loops (their banners): one 1.3 GB case
  #                                   whatever the input; the known-OOM masks off
  #   rsc_serialize   an uncapped element count asks for gigabytes within seconds, as retail's does (the
  #                   F-072 class, docs/history/review_20261103/README.md): mask it in the target first
  #   dxbc_spirv      dxbc-spirv on malformed programs, each found within a minute: a function that calls
  #                   itself never ends FunctionCleanupPass::determineFunctionCallDepth; loadSrc and
  #                   emitLoad / loadDescriptor recurse until the stack ends; setUavFlagsForStore binds
  #                   a null ResourceInfo; IoMap::emitDynamicLoadFunction runs past 10 s
  case "$name" in
    text_codec3 | string_serialize2 | rsc_serialize | dxbc_spirv) limit="-runs=1";;
  esac
  local slow=20                                 # seconds one input may take before it is a finding
  [ "$name" = text_codec3 ] && slow=300         # its one case takes about 20 s on a CI runner
  "$1" "$limit" -timeout="$slow" -rss_limit_mb=3072 -malloc_limit_mb=2048 -print_final_stats=1 \
    -artifact_prefix="$3/crashes/$name-" "$3/corpus/$name" > "$3/logs/$name.log" 2>&1
  echo $? > "$3/logs/$name.rc"
}
export -f run_one
printf '%s\n' "${TARGETS[@]}" | xargs -P "$PAR" -I{} bash -c 'run_one "$@"' _ {} "$SECS" "$WORK"

bad=0
for t in "${TARGETS[@]}"; do
  name="$(basename "$t")"
  name="${name#fuzz_}"
  rc="$(cat "$WORK/logs/$name.rc" 2>/dev/null || echo none)"
  runs="$(sed -nE 's/^stat::number_of_executed_units: *//p' "$WORK/logs/$name.log")"
  if [ "$rc" = 0 ]; then
    printf 'ok    %-22s %s runs\n' "$name" "${runs:-?}"
  else
    bad=$((bad + 1))
    printf 'FAIL  %-22s exit %s, %s runs\n' "$name" "$rc" "${runs:-?}"
    grep -m3 -E 'ERROR: |runtime error|SUMMARY: ' "$WORK/logs/$name.log" | sed 's/^/        /'
  fi
done
echo "${#TARGETS[@]} targets, $bad failing, ${SECS} s each"
[ "$bad" = 0 ]
