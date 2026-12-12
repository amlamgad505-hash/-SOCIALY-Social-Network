#!/usr/bin/env bash
# Starts the server on a throw-away data dir, runs API tests, kills it HARD (kill -9),
# restarts and verifies persistence, then does a graceful restart and verifies again.
# usage: tests/run_api_tests.sh path/to/socialy_server [web_dir]
set -u
BIN=${1:-build/socialy_server}; WEB=${2:-web}; PORT=8099; D=$(mktemp -d); URL=http://127.0.0.1:$PORT
start() { "$BIN" --port $PORT --data "$D/data" --web "$WEB" > "$D/server.log" 2>&1 & PID=$!; for i in $(seq 1 50); do curl -s -o /dev/null $URL/api/me && return 0; sleep 0.1; done; echo "server did not start"; cat "$D/server.log"; exit 1; }
start
python3 tests/api_test.py setup $URL "$D/state.json" || { echo "SETUP FAILED"; kill $PID; exit 1; }
echo "--- kill -9 (simulated crash), restart, verify persistence"
kill -9 $PID; wait $PID 2>/dev/null; start
head -1 "$D/server.log"
python3 tests/api_test.py verify $URL "$D/state.json" || { echo "VERIFY 1 FAILED"; kill $PID; exit 1; }
echo "--- graceful stop (SIGINT), restart, verify again"
kill -INT $PID; wait $PID 2>/dev/null; start
head -1 "$D/server.log"
python3 tests/api_test.py verify $URL "$D/state.json"; RC=$?
kill $PID 2>/dev/null; wait $PID 2>/dev/null
[ $RC -eq 0 ] && echo "ALL API + PERSISTENCE TESTS PASSED" || echo "VERIFY 2 FAILED"
exit $RC
