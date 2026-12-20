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

# Install vcpkg if not present
if [ ! -d "$REPO_DIR/.vcpkg" ]; then
    echo "Installing vcpkg..."
    git clone https://github.com/microsoft/vcpkg.git "$REPO_DIR/.vcpkg"
    "$REPO_DIR/.vcpkg/bootstrap-vcpkg.sh"
fi

# Bootstrap toolchain
export VCPKG_ROOT="$REPO_DIR/.vcpkg"
"$VCPKG_ROOT/vcpkg" integrate install

# Configure CMake
echo "Configuring CMake..."
mkdir -p build
cd build
cmake .. -DCMAKE_BUILD_TYPE="$MODE" -DVCPKG_TARGET_TRIPLET=x64-linux

# Build
echo "Building..."
cmake --build . --config "$MODE" -j$(nproc)

echo "=== Build Complete ==="
echo "Artifacts in: $(pwd)/$MODE/"
