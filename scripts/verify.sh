#!/usr/bin/env bash
# Configure, build, test, benchmark and document the project in one go.
set -euo pipefail

build_dir="${1:-build}"

cmake -S . -B "$build_dir" -DCMAKE_BUILD_TYPE=Release
cmake --build "$build_dir" --config Release --parallel
ctest --test-dir "$build_dir" -C Release --output-on-failure
cmake --build "$build_dir" --config Release --target run_benchmarks
cmake --build "$build_dir" --config Release --target docs

echo "build, tests, benchmarks and documentation finished"
