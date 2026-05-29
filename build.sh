#!/usr/bin/env bash
set -euo pipefail

# ascii-kicker-2026 — build helper
# Usage: ./build.sh [run]

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="${SCRIPT_DIR}/build"

echo "==> Configuring CMake..."
cmake -S "${SCRIPT_DIR}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release

echo "==> Building..."
cmake --build "${BUILD_DIR}" -- -j"$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)"

echo "==> Done — binary at ${BUILD_DIR}/plasma"

# Copy assets to build directory so binary finds them alongside itself
for asset in ascii_logos.txt ascii_kicker.mp3; do
    if [ -f "${SCRIPT_DIR}/${asset}" ]; then
        cp -f "${SCRIPT_DIR}/${asset}" "${BUILD_DIR}/${asset}" 2>/dev/null || true
    fi
done

if [ "${1:-}" = "run" ]; then
    echo "==> Running..."
    cd "${BUILD_DIR}"
    exec ./plasma
fi
