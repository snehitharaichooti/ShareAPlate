#!/usr/bin/env bash
# ShareAPlate - build the C++ backend and run unit tests (Linux / macOS)
set -euo pipefail
cd "$(dirname "$0")"
cmake -S backend -B backend/build -DCMAKE_BUILD_TYPE=Release "$@"
cmake --build backend/build -j
(cd backend/build && ctest --output-on-failure)
echo "Build OK. Start the server with: ./run_backend.sh"
