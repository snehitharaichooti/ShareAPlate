@echo off
REM ---------------------------------------------------------------------------
REM  ShareAPlate - build the C++ backend and run the unit tests (Windows)
REM  Requires: CMake 3.14+ and either Visual Studio 2019/2022 (C++ workload)
REM            or MinGW-w64 (then run:  build_backend.bat -G "MinGW Makefiles")
REM ---------------------------------------------------------------------------
setlocal
cd /d "%~dp0"

if exist "C:\Program Files\CodeBlocks\MinGW\bin\g++.exe" set "PATH=C:\Program Files\CodeBlocks\MinGW\bin;%PATH%"

where cmake >nul 2>nul
if errorlevel 1 (
    echo [ERROR] CMake was not found on PATH. Install it from https://cmake.org/download/
    echo         or use the "Developer Command Prompt for Visual Studio", which includes it.
    exit /b 1
)

echo === Configuring ===
cmake -S backend -B backend\build -DCMAKE_BUILD_TYPE=Release %*
if errorlevel 1 goto :fail

echo === Compiling (first build takes about a minute) ===
cmake --build backend\build --config Release
if errorlevel 1 goto :fail

echo === Running unit tests ===
pushd backend\build
ctest -C Release --output-on-failure
set TEST_RESULT=%errorlevel%
popd
if not "%TEST_RESULT%"=="0" goto :fail

echo.
echo Build OK. Start the server with:  run_backend.bat
exit /b 0

:fail
echo.
echo [ERROR] Build or tests failed - see messages above.
exit /b 1
