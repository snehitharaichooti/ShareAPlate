@echo off
REM ShareAPlate - install Python packages (first time) and start the Streamlit UI (Windows)
setlocal
cd /d "%~dp0"

where python >nul 2>nul
if errorlevel 1 (
    echo [ERROR] Python was not found on PATH. Install Python 3.9+ from https://www.python.org/downloads/
    exit /b 1
)

if not exist ".venv\Scripts\python.exe" (
    echo === Creating virtual environment .venv ===
    python -m venv .venv
    if errorlevel 1 exit /b 1
    ".venv\Scripts\python.exe" -m pip install --upgrade pip
    ".venv\Scripts\python.exe" -m pip install -r frontend\requirements.txt
    if errorlevel 1 exit /b 1
)

echo === Starting Streamlit on http://localhost:8501 ===
".venv\Scripts\python.exe" -m streamlit run frontend\app.py
