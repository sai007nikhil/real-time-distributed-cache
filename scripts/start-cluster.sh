#!/bin/bash

set -e

SCRIPT_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"

echo "Starting DistCache cluster..."

cd "$PROJECT_ROOT"

# Build the Docker image
echo "Building Docker image..."
docker-compose build

# Start the cluster
echo "Starting services..."
docker-compose up -d

# Wait for services to be ready
echo "Waiting for services to be ready..."
sleep 5

# Check status
docker-compose ps

echo ""
echo "Cluster started successfully!"
echo ""
echo "Services:"
echo "  - etcd:       http://localhost:2379"
echo "  - Node 1:     redis://localhost:6379"
echo "  - Node 2:     redis://localhost:6380"
echo "  - Node 3:     redis://localhost:6381"
echo ""
echo "To connect with Redis CLI:"
echo "  docker exec -it distcache-cli redis-cli -h node1"
echo ""
echo "To view logs:"
echo "  docker-compose logs -f"
echo ""
echo "To stop the cluster:"
echo "  ./scripts/stop-cluster.sh"