#!/usr/bin/env bash
# Configures and builds the fuzz tests from /pepp into the current directory. Run from the build directory.
set -euo pipefail

cmake -S /pepp -B . -G Ninja -DPEPP_ENABLE_FUZZING=ON -DPEPP_FUZZING_MODE=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build .
