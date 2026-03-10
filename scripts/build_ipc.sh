#!/bin/bash
# Build the IPC applications (producer and consumer)

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"

# Create build directory if it doesn't exist
if [ ! -d "$PROJECT_ROOT/build" ]; then
    mkdir -p "$PROJECT_ROOT/build"
fi

cd "$PROJECT_ROOT/build"

# Configure if CMakeCache.txt doesn't exist
if [ ! -f CMakeCache.txt ]; then
    cmake ..
fi

# Build IPC targets
make producer consumer

echo "IPC applications built successfully"
