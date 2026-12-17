#!/usr/bin/env bash
# Builds and runs the tests of the consoles' OS layer that run on the build machine
# (src/tests/nativeaot/Console/HostTests), then the tests of the consoles' SDK scripts.
# Needs cmake, ninja, a C/C++ compiler and python3.
#
# Usage: run-host-tests.sh [build directory]
set -euo pipefail

repo="$(cd "$(dirname "$0")/../.." && pwd -P)"
build="${1:-$repo/artifacts/obj/console-host-tests}"

cmake -G Ninja -S "$repo/src/tests/nativeaot/Console/HostTests" -B "$build" -DCMAKE_BUILD_TYPE=Debug
cmake --build "$build"
ctest --test-dir "$build" --output-on-failure

for test in "$repo"/eng/consoles/*/test_*.py; do
  python3 -I "$test"
done
