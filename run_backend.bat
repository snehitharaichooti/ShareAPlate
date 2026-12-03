@echo off
REM ShareAPlate - start the C++ REST API on http://127.0.0.1:8080 (Windows)
setlocal
cd /d "%~dp0"

set "EXE="
if exist "backend\build\Release\shareaplate_server.exe" set "EXE=backend\build\Release\shareaplate_server.exe"
if not defined EXE if exist "backend\build\shareaplate_server.exe" set "EXE=backend\build\shareaplate_server.exe"
if not defined EXE (
    echo [ERROR] shareaplate_server.exe not found. Run build_backend.bat first.
    exit /b 1
)

"%EXE%" --port 8080 --data "%~dp0data" %*
