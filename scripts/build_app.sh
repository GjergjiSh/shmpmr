#!/bin/bash
# Build the demo application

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

# Build only the executable target
make shm_pmr_demo

echo "Application built successfully"
