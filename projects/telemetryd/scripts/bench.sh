#!/usr/bin/env bash
# Benchmark telemetryd across worker counts (run from projects/telemetryd).
#
#   scripts/bench.sh                         CPU-light work: shows queue/lock overhead
#   DELAY_US=50 scripts/bench.sh             simulated 50 µs of work per sample: shows worker scaling
#   CLIENTS=16 SAMPLES=100000 scripts/bench.sh
set -euo pipefail

PORT=${PORT:-9123}
CLIENTS=${CLIENTS:-8}
SAMPLES=${SAMPLES:-100000}
DELAY_US=${DELAY_US:-0}
WORKERS_LIST=${WORKERS_LIST:-"1 2 4 8"}

cmake --preset release >/dev/null
cmake --build --preset release -j >/dev/null
BIN=build/release

echo "clients=$CLIENTS samples/client=$SAMPLES process_delay=${DELAY_US}us  ($(nproc) CPUs)"
for w in $WORKERS_LIST; do
    "$BIN/telemetryd" --port "$PORT" --workers "$w" --queue 65536 \
        --process-delay-us "$DELAY_US" --log-level warn >/dev/null &
    pid=$!
    for _ in $(seq 50); do  # wait until it accepts connections
        (exec 3<>"/dev/tcp/127.0.0.1/$PORT") 2>/dev/null && break
        sleep 0.1
    done
    printf 'workers=%-2s ' "$w"
    "$BIN/telemetry_bench" --port "$PORT" --clients "$CLIENTS" --samples "$SAMPLES"
    kill -TERM "$pid"
    wait "$pid" || true
done
