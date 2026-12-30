#!/usr/bin/env bash
# leg.sh <label> <stripped exe> <mode> <frames> -- one stress run with a PMU collect, an IBS op collect and a memory snapshot.
# The perf lock must be held (tools/game_dirs.sh env) and CENSUS_OUT set. Restores the exe and settings.cfg at exit.
set -u
LABEL=$1; EXE=$2; MODE=$3; FRAMES=$4
W=$(cd "$(dirname "$0")" && pwd)
CLI="/c/Program Files/AMD/AMDuProf/bin/AMDuProfCLI.exe"
BASE=$(cd "$W/../../.." && pwd)
[ -n "${BANISHED_DIR:-}" ] || { echo "no BANISHED_DIR"; exit 1; }
OUT=${CENSUS_OUT:?set CENSUS_OUT to a directory outside the repo}/$LABEL; mkdir -p "$OUT"
CFG="$USERPROFILE/Documents/Banished/settings.cfg"
cp -f "$BANISHED_DIR/OpenBA.exe" "$OUT/exe.bak"; cp -f "$CFG" "$OUT/settings.bak"
restore() { cp -f "$OUT/exe.bak" "$BANISHED_DIR/OpenBA.exe"; cp -f "$OUT/settings.bak" "$CFG"; echo "restored"; }
trap restore EXIT
rm -f "$BANISHED_DIR/standalone_stress.csv"
cp -f "$EXE" "$BANISHED_DIR/OpenBA.exe"
export BANISHED_STRESS_COMPPROF=0
cd "$BASE" || exit 1
tools/stress_run.sh --no-build --label "census_$LABEL" --mode "$MODE" --frames "$FRAMES" --baseline none > "$OUT/stress.log" 2>&1 &
SR=$!
# wait for the harness' first CSV row (frame 600), then collect
for i in $(seq 1 400); do
    [ -f "$BANISHED_DIR/standalone_stress.csv" ] && [ "$(grep -vc '^#\|^wall' "$BANISHED_DIR/standalone_stress.csv")" -ge 1 ] && break
    kill -0 $SR 2>/dev/null || { echo "stress_run died"; tail -20 "$OUT/stress.log"; exit 2; }
    sleep 1
done
PID=$(powershell -NoProfile -Command "(Get-Process OpenBA | Where-Object { \$_.Path -eq 'C:\GOG Games\Banished\OpenBA.exe' }).Id" | tr -d '\r' | head -1)
echo "pid $PID row: $(tail -1 "$BANISHED_DIR/standalone_stress.csv" | cut -c1-60)"
col() { # name event secs
    rm -rf "$OUT/$1"
    python -I "$(cygpath -m "$W")/thr.py" "$PID" "$(cygpath -m "$OUT")/$1.t0.json"
    "$CLI" collect -e $2 -p "$PID" -d "$3" -m 2048 -o "$(cygpath -w "$OUT")\\$1" </dev/null 2>&1 | grep -v -i warn | tail -2
    python -I "$(cygpath -m "$W")/thr.py" "$PID" "$(cygpath -m "$OUT")/$1.t1.json"
    echo "$1 end row: $(tail -1 "$BANISHED_DIR/standalone_stress.csv" | cut -c1-60)"
    [ "$1" = pmc ] || python -I "$(cygpath -m "$W")/snap.py" "$PID" "$(cygpath -m "$OUT")/$1"
}
col pmc "event=pmcx76,interval=250000 -e event=pmcxd6,umask=0xa2,interval=100000 -e event=pmcxd6,umask=0x01,interval=250000 -e event=pmcxc1,interval=500000" 15
col dense event=ibs-op,interval=50000 30
wait $SR; echo "stress rc $?"
grep -E "machine load|CLEAN|results ->|SAME|pop" "$OUT/stress.log" | head
D=$(sed -n 's/^== done: //p' "$OUT/stress.log"); echo "$D" > "$OUT/results_dir"
tail -25 "$OUT/stress.log"
