#!/usr/bin/env bash
# ROC-STAB-001 regression and timing matrix.
#
# Runs inside a memory- and CPU-capped container so a sanitizer build or a
# parallel CTest run cannot exhaust the host. Every run keeps its own log and a
# 1 s resource trace (PSI, load, memory, swap). Limits are not changed: 250 ms
# daemon target, 375 ms thermal fixture budget, 60 s D-Bus and 30 s CTest limits.
#
# Usage (from the repository root):
#   tools/roc-stab-matrix.sh build  <release|asan> [jobs]
#   tools/roc-stab-matrix.sh ctest  <release|asan> <runs> <ctest-jobs> [regex]
#   tools/roc-stab-matrix.sh stress <release|asan> <runs> <busy-loops> [regex]
#   tools/roc-stab-matrix.sh summary
#
# Environment: ROC_IMAGE (default localhost/ro-control-build:f44),
# ROC_MEMORY (default 4g), ROC_CPUS (default 6), ROC_OUT (default
# build/roc-stab-001).
set -euo pipefail

image=${ROC_IMAGE:-localhost/ro-control-build:f44}
memory=${ROC_MEMORY:-4g}
cpus=${ROC_CPUS:-6}
root=$(git rev-parse --show-toplevel)
out=${ROC_OUT:-build/roc-stab-001}
mkdir -p "$root/$out/logs"

container() {
  podman run --rm --memory="$memory" --memory-swap="$memory" --cpus="$cpus" \
    --pids-limit=4096 -v "$root":/src:Z -w /src \
    -e QT_QPA_PLATFORM=offscreen -e QT_QUICK_CONTROLS_STYLE=Basic \
    -e ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 \
    -e UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
    "$image" bash -c "$1"
}

builddir() {
  case "$1" in
  release) echo build/roc-stab-release ;;
  asan) echo build/roc-stab-asan ;;
  *) echo "unknown flavor: $1" >&2; exit 2 ;;
  esac
}

# Records the host view of resources once per second.
trace_resources() {
  local file=$1
  {
    echo "# nproc=$(nproc) cpus_limit=$cpus memory_limit=$memory"
    echo "epoch_ms,load1,mem_available_kb,swap_free_kb,cpu_some_avg10,mem_some_avg10,mem_full_avg10,io_some_avg10"
    while :; do
      local now load mem swap cpu memsome memfull io
      now=$(date +%s%3N)
      load=$(cut -d' ' -f1 /proc/loadavg)
      mem=$(awk '/MemAvailable/{print $2}' /proc/meminfo)
      swap=$(awk '/SwapFree/{print $2}' /proc/meminfo)
      cpu=$(awk '/some/{split($2,a,"=");print a[2]}' /proc/pressure/cpu)
      memsome=$(awk '/some/{split($2,a,"=");print a[2]}' /proc/pressure/memory)
      memfull=$(awk '/full/{split($2,a,"=");print a[2]}' /proc/pressure/memory)
      io=$(awk '/some/{split($2,a,"=");print a[2]}' /proc/pressure/io)
      echo "$now,$load,$mem,$swap,$cpu,$memsome,$memfull,$io"
      sleep 1
    done
  } >"$file"
}

# Stops before starting if the host is already short of memory.
require_headroom() {
  local available
  available=$(awk '/MemAvailable/{print int($2/1024)}' /proc/meminfo)
  local need=${memory%g}
  need=$((need * 1024 + 1024))
  if ((available < need)); then
    echo "Only ${available} MiB available; need ${need} MiB (limit ${memory} + 1 GiB host reserve)." >&2
    exit 3
  fi
}

cmd=${1:-}
case "$cmd" in
build)
  flavor=$2
  jobs=${3:-2}
  require_headroom
  dir=$(builddir "$flavor")
  if [[ $flavor == release ]]; then
    flags="-DCMAKE_BUILD_TYPE=Release"
  else
    flags="-DCMAKE_BUILD_TYPE=Debug -DENABLE_ASAN=ON -DENABLE_UBSAN=ON"
  fi
  container "cmake -B $dir -GNinja $flags -DBUILD_TESTS=ON -DREQUIRE_TRANSLATIONS=ON >/dev/null && cmake --build $dir --parallel $jobs" \
    2>&1 | tee "$root/$out/logs/build-$flavor.log" | tail -20
  ;;
ctest | stress)
  flavor=$2
  runs=$3
  arg=$4
  regex=${5:-}
  require_headroom
  dir=$(builddir "$flavor")
  for run in $(seq 1 "$runs"); do
    stamp=$(date +%Y%m%d-%H%M%S)
    if [[ $cmd == ctest ]]; then
      name="$flavor-j$arg-run$run-$stamp"
      jobs=$arg
      load=""
    else
      name="$flavor-stress$arg-run$run-$stamp"
      jobs=1
      # Controlled CPU load inside the same cgroup as the tests.
      load="for i in \$(seq 1 $arg); do (while :; do :; done) & done;"
    fi
    trace_resources "$root/$out/logs/$name.resources.csv" &
    tracer=$!
    start=$(date +%s%3N)
    set +e
    container "$load python3 packaging/scripts/run-ctest.py $dir --output-on-failure -j $jobs ${regex:+-R '$regex'}; status=\$?; kill \$(jobs -p) 2>/dev/null; exit \$status" \
      >"$root/$out/logs/$name.log" 2>&1
    status=$?
    set -e
    kill "$tracer" 2>/dev/null || true
    end=$(date +%s%3N)
    # CTest keeps every test's full output, including the thermal gap lines.
    cp "$root/$dir/Testing/Temporary/LastTest.log" \
      "$root/$out/logs/$name.full.log" 2>/dev/null || true
    echo "$name status=$status wall_ms=$((end - start))" | tee -a "$root/$out/runs.txt"
  done
  ;;
summary)
  cat "$root/$out/runs.txt" 2>/dev/null || true
  echo
  echo "Thermal gaps (baseline/auth/inventory and profile Set):"
  grep -H -E "Maximum GPU sampling gap" "$root/$out"/logs/*.full.log 2>/dev/null || true
  echo
  echo "Failed or timed-out tests:"
  grep -H -E "\*\*\*Failed|Timeout|\*\*\*Exception" "$root/$out"/logs/*.log 2>/dev/null || true
  ;;
*)
  sed -n '2,17p' "$0"
  exit 2
  ;;
esac
