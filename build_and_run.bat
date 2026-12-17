@echo off
rem Builds the program and starts it. Double-click this file. Close the old program window first.
cd /d "%~dp0"
set PATH=C:\msys64\ucrt64\bin;%PATH%

cmake -S . -B build -G "MinGW Makefiles" -DEPFR_WITH_MYSQL=ON
if errorlevel 1 exit /b 1
echo Building...
cmake --build build
if errorlevel 1 (
    echo.
    echo BUILD FAILED. If you see "Permission denied", the old program is still running.
    echo Close its window, then double-click this file again.
    pause
    exit /b 1
)

echo.
echo Starting the program. Keep this window open while you use it. Close it to stop.
build\epfr_inventory.exe
pause
