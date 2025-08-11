#!/bin/bash

set -e

SCRIPT_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"

echo "Stopping DistCache cluster..."

cd "$PROJECT_ROOT"

# Stop all services
docker-compose down

echo "Cluster stopped."

# Optionally remove volumes
read -p "Remove data volumes? (y/N) " -n 1 -r
echo
if [[ $REPLY =~ ^[Yy]$ ]]; then
    docker-compose down -v
    echo "Data volumes removed."
fi