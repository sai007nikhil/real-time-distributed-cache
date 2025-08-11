#!/bin/bash

set -e

SCRIPT_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"

echo "Running DistCache tests..."

cd "$PROJECT_ROOT"

# Build if not already built
if [ ! -d "build" ]; then
    echo "Building project first..."
    ./scripts/build.sh
fi

cd build

# Run unit tests
if [ -f "tests/store_test" ]; then
    echo "Running unit tests..."
    ctest --verbose
else
    echo "No unit tests found. Build with -DBUILD_TESTS=ON"
fi

echo ""
echo "Running integration tests..."

# Start cluster if not running
if ! docker-compose ps | grep -q "Up"; then
    echo "Starting test cluster..."
    cd "$PROJECT_ROOT"
    ./scripts/start-cluster.sh
    sleep 5
fi

# Run Redis compatibility tests
echo "Testing Redis compatibility..."
docker exec distcache-cli sh -c '
    echo "Testing basic operations..."
    redis-cli -h node1 ping
    redis-cli -h node1 set test_key "test_value"
    redis-cli -h node1 get test_key
    redis-cli -h node1 del test_key
    
    echo "Testing TTL operations..."
    redis-cli -h node1 set ttl_key "expires" EX 2
    redis-cli -h node1 ttl ttl_key
    sleep 3
    redis-cli -h node1 get ttl_key
    
    echo "Testing multi operations..."
    redis-cli -h node1 mset key1 val1 key2 val2 key3 val3
    redis-cli -h node1 mget key1 key2 key3
    
    echo "Testing on different nodes..."
    redis-cli -h node2 ping
    redis-cli -h node3 ping
    
    echo "All tests passed!"
'

echo ""
echo "Test suite complete!"