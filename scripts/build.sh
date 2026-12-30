#!/bin/bash
# DevSil Build Script
# Usage: ./scripts/build.sh [debug|release|perf]

set -euo pipefail

MODE="${1:-release}"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"

echo "=== DevSil Build System ==="
echo "Mode: $MODE"
echo "Repository: $REPO_DIR"

if [ "$MODE" != "debug" ] && [ "$MODE" != "release" ] && [ "$MODE" != "perf" ]; then
    echo "Usage: $0 [debug|release|perf]" >&2
    exit 2
fi

for tool in cmake make git python3; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "Missing required tool: $tool" >&2
        echo "Install CMake 3.22+, a C++20 compiler, and GNU Make for your Linux distribution." >&2
        exit 127
    fi
done

if ! command -v c++ >/dev/null 2>&1 &&
   ! command -v g++ >/dev/null 2>&1 &&
   ! command -v clang++ >/dev/null 2>&1; then
    echo "Missing required tool: C++20 compiler (g++ or clang++)" >&2
    exit 127
fi

# vcpkg is optional. If VCPKG_ROOT is set, use its CMake toolchain file.
CMAKE_ARGS=()
if [ -n "${VCPKG_ROOT:-}" ] && [ -f "$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" ]; then
    CMAKE_ARGS+=("-DCMAKE_TOOLCHAIN_FILE=$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake")
fi

# Configure CMake
echo "Configuring CMake..."
cmake -S "$REPO_DIR" -B "$REPO_DIR/build" \
    -DCMAKE_BUILD_TYPE="$MODE" \
    "${CMAKE_ARGS[@]}"

# Build
echo "Building..."
cmake --build "$REPO_DIR/build" --parallel "$(nproc)"

echo "=== Build Complete ==="
echo "Artifacts in: $REPO_DIR/build/src/"
