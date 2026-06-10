#!/bin/bash
# Integration tests for POST /route endpoint
# Run: bash test_route.sh

set -e

SERVER_PID=""
CONFIG_PATH="/home/hx/ch-routing-engine/ch-server/config.json"
SERVER_BIN="/home/hx/ch-routing-engine/build/debug/ch-server/ch-server"
BASE_URL="http://localhost:8080"
PASS=0
FAIL=0

cleanup() {
    if [ -n "$SERVER_PID" ]; then
        kill "$SERVER_PID" 2>/dev/null || true
        wait "$SERVER_PID" 2>/dev/null || true
    fi
}

trap cleanup EXIT

# ── Start server ────────────────────────────────────────────────────────
echo "=== Starting ch-server ==="
"$SERVER_BIN" "$CONFIG_PATH" &
SERVER_PID=$!

# Wait for server to be ready (poll /health)
echo "Waiting for server to be ready..."
for i in $(seq 1 30); do
    if curl -s "$BASE_URL/health" >/dev/null 2>&1; then
        echo "Server is ready."
        break
    fi
    if [ "$i" -eq 30 ]; then
        echo "ERROR: Server did not start within 30 seconds."
        exit 1
    fi
    sleep 0.5
done

# ── Test helper ──────────────────────────────────────────────────────────
run_test() {
    local name="$1"
    local expected_code="$2"
    local data="$3"
    local extra_check="$4"  # optional: grep pattern that must appear in body

    echo ""
    echo "--- Test: $name ---"
    
    local response
    response=$(curl -s -w "\n%{http_code}" -X POST "$BASE_URL/route" \
        -H "Content-Type: application/json" \
        -d "$data" 2>&1)
    
    local http_code
    http_code=$(echo "$response" | tail -1)
    local body
    body=$(echo "$response" | sed '$d')

    echo "  HTTP code: $http_code"
    echo "  Body: $body"

    if [ "$http_code" -eq "$expected_code" ]; then
        if [ -n "$extra_check" ]; then
            if echo "$body" | grep -q "$extra_check"; then
                echo "  PASS"
                PASS=$((PASS + 1))
            else
                echo "  FAIL (body missing pattern: $extra_check)"
                FAIL=$((FAIL + 1))
            fi
        else
            echo "  PASS"
            PASS=$((PASS + 1))
        fi
    else
        echo "  FAIL (expected HTTP $expected_code, got $http_code)"
        FAIL=$((FAIL + 1))
    fi
}

# ── Test 1: Valid route request → 200 with non-empty path ───────────────
run_test "Valid route (distance)" 200 \
    '{"source":{"lat":0.01,"lon":0.01},"target":{"lat":0.03,"lon":0.03},"objective":"distance"}' \
    '"status":"success"'

# Verify path is non-empty by checking for path array
echo ""
echo "--- Test 1b: Verify path is non-empty ---"
response=$(curl -s -X POST "$BASE_URL/route" \
    -H "Content-Type: application/json" \
    -d '{"source":{"lat":0.01,"lon":0.01},"target":{"lat":0.03,"lon":0.03}}')
if echo "$response" | grep -q '"path":\[' && echo "$response" | grep -q '"distance_meters"'; then
    echo "  PASS (path array and distance_meters present)"
    PASS=$((PASS + 1))
else
    echo "  FAIL (missing path or distance_meters)"
    FAIL=$((FAIL + 1))
fi

# ── Test 2: Invalid JSON → 400 ──────────────────────────────────────────
run_test "Invalid JSON" 400 'not valid json'

# ── Test 3: Missing source/target fields → 400 ──────────────────────────
run_test "Missing target" 400 '{"source":{"lat":0.01,"lon":0.01}}'

run_test "Missing source.lat" 400 \
    '{"source":{"lon":0.01},"target":{"lat":0.03,"lon":0.03}}'

# ── Test 4: Unreachable target (way out of bounds) → 400 ────────────────
run_test "Unreachable target" 400 \
    '{"source":{"lat":0.01,"lon":0.01},"target":{"lat":99.0,"lon":99.0}}'

# ── Test 5: Time objective ──────────────────────────────────────────────
run_test "Time objective" 200 \
    '{"source":{"lat":0.01,"lon":0.01},"target":{"lat":0.03,"lon":0.03},"objective":"time"}' \
    '"time_seconds"'

# ── Test 6: Instructions present ────────────────────────────────────────
echo ""
echo "--- Test 6: Instructions present ---"
response=$(curl -s -X POST "$BASE_URL/route" \
    -H "Content-Type: application/json" \
    -d '{"source":{"lat":0.01,"lon":0.01},"target":{"lat":0.03,"lon":0.03}}')
if echo "$response" | grep -q '"instructions"'; then
    echo "  PASS (instructions present)"
    PASS=$((PASS + 1))
else
    echo "  FAIL (missing instructions)"
    FAIL=$((FAIL + 1))
fi

# ── Test 7: Health endpoint still works ─────────────────────────────────
echo ""
echo "--- Test 7: Health endpoint ---"
health=$(curl -s "$BASE_URL/health")
if echo "$health" | grep -q '"status":"ok"'; then
    echo "  PASS (health endpoint OK)"
    PASS=$((PASS + 1))
else
    echo "  FAIL (health endpoint broken)"
    FAIL=$((FAIL + 1))
fi

# ── Summary ─────────────────────────────────────────────────────────────
echo ""
echo "=============================================="
echo "  Results: $PASS passed, $FAIL failed"
echo "=============================================="

if [ "$FAIL" -gt 0 ]; then
    exit 1
fi

exit 0
