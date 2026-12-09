#!/usr/bin/env bash
set -euo pipefail

command -v ninja >/dev/null || sudo apt-get install -y ninja-build

# Use ccache when it is installed (CI sets it up, locally it is optional).
launcher=()
if command -v ccache >/dev/null; then
  launcher=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
fi

cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DCMAKE_C_COMPILER=gcc \
  -DCMAKE_CXX_COMPILER=g++ \
  ${launcher[@]+"${launcher[@]}"}

cmake --build build

echo "Build completed successfully."
