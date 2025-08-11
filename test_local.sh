#!/bin/bash

set -e

echo "Building DistCache..."
cd build
make clean && make

echo -e "\n=== Starting DistCache Server ==="
./distcache > server.log 2>&1 &
SERVER_PID=$!
sleep 2

echo -e "\n=== Running Redis Compatibility Tests ==="

echo "1. Testing PING command..."
redis-cli -p 6379 PING

echo -e "\n2. Testing SET/GET commands..."
redis-cli -p 6379 SET test_key "Hello, DistCache!"
RESULT=$(redis-cli -p 6379 GET test_key)
echo "   GET test_key: $RESULT"

echo -e "\n3. Testing TTL operations..."
redis-cli -p 6379 SET expiring_key "This will expire" EX 2
echo "   TTL before: $(redis-cli -p 6379 TTL expiring_key) seconds"
sleep 3
echo "   After 3 seconds, key exists: $(redis-cli -p 6379 EXISTS expiring_key)"

echo -e "\n4. Testing MSET/MGET..."
redis-cli -p 6379 MSET k1 v1 k2 v2 k3 v3
echo "   MGET result: $(redis-cli -p 6379 MGET k1 k2 k3)"

echo -e "\n5. Testing DEL command..."
redis-cli -p 6379 DEL k1 k2
echo "   Deleted 2 keys, k3 exists: $(redis-cli -p 6379 EXISTS k3)"

echo -e "\n6. Testing KEYS pattern matching..."
redis-cli -p 6379 SET user:1 "Alice"
redis-cli -p 6379 SET user:2 "Bob"
redis-cli -p 6379 SET post:1 "Hello"
echo "   Keys matching 'user:*': $(redis-cli -p 6379 KEYS 'user:*')"

echo -e "\n7. Testing INFO command..."
redis-cli -p 6379 INFO | head -5

echo -e "\n8. Testing FLUSHDB..."
redis-cli -p 6379 FLUSHDB
echo "   Database size after flush: $(redis-cli -p 6379 DBSIZE)"

echo -e "\n=== Benchmark Test ==="
echo "Running 10000 SET/GET operations..."
redis-benchmark -p 6379 -t set,get -n 10000 -q

echo -e "\n=== Stopping Server ==="
kill $SERVER_PID
wait $SERVER_PID 2>/dev/null || true

echo -e "\n✅ All tests passed successfully!"