#!/usr/bin/env bash
# ShareAPlate - start the C++ REST API on http://127.0.0.1:8080 (Linux / macOS)
set -euo pipefail
cd "$(dirname "$0")"
exec ./backend/build/shareaplate_server --port 8080 --data "$(pwd)/data" "$@"
