#!/bin/bash

set -e

SCRIPT_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"

# Simple development helper script
case "$1" in
    build)
        "$SCRIPT_DIR/build.sh"
        ;;
    start)
        "$SCRIPT_DIR/start-cluster.sh"
        ;;
    stop)
        "$SCRIPT_DIR/stop-cluster.sh"
        ;;
    test)
        "$SCRIPT_DIR/test.sh"
        ;;
    clean)
        echo "Cleaning build artifacts..."
        rm -rf "$PROJECT_ROOT/build"
        docker-compose down -v
        echo "Clean complete!"
        ;;
    logs)
        docker-compose logs -f ${2:-}
        ;;
    cli)
        NODE=${2:-node1}
        echo "Connecting to $NODE..."
        docker exec -it distcache-cli redis-cli -h $NODE
        ;;
    benchmark)
        NODE=${2:-node1}
        echo "Running benchmark against $NODE..."
        docker exec distcache-cli redis-benchmark -h $NODE -q
        ;;
    *)
        echo "DistCache Development Helper"
        echo ""
        echo "Usage: $0 {command} [options]"
        echo ""
        echo "Commands:"
        echo "  build       - Build the project"
        echo "  start       - Start the 3-node cluster"
        echo "  stop        - Stop the cluster"
        echo "  test        - Run all tests"
        echo "  clean       - Clean build and Docker volumes"
        echo "  logs [node] - Show logs (optionally for specific node)"
        echo "  cli [node]  - Connect Redis CLI to node (default: node1)"
        echo "  benchmark   - Run Redis benchmark"
        echo ""
        echo "Examples:"
        echo "  $0 build"
        echo "  $0 start"
        echo "  $0 cli node2"
        echo "  $0 logs node1"
        ;;
esac