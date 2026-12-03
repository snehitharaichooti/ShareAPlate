#!/usr/bin/env bash
# ShareAPlate - install Python packages (first time) and start Streamlit (Linux / macOS)
set -euo pipefail
cd "$(dirname "$0")"
if [ ! -x .venv/bin/python ]; then
  python3 -m venv .venv
  .venv/bin/python -m pip install --upgrade pip
  .venv/bin/python -m pip install -r frontend/requirements.txt
fi
exec .venv/bin/python -m streamlit run frontend/app.py
