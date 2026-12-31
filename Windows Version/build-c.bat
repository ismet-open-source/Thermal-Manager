@echo off
title Thermal Manager v0.2.0 (Windows C) - EXE Builder
where gcc >nul 2>&1
if not errorlevel 1 (
    echo Compiling with MinGW GCC...
    gcc -O2 -mwindows src/main.c src/campfire_win.c -o ThermalManagerC.exe -luser32 -lgdi32 -lshell32 -lcomctl32 -lm
    if errorlevel 1 (pause & exit /b 1)
    echo [OK] ThermalManagerC.exe ready!
    pause
    exit /b 0
)
where cl >nul 2>&1
if not errorlevel 1 (
    echo Compiling with MSVC...
    cl /O2 /utf-8 /Fe:ThermalManagerC.exe src\main.c src\campfire_win.c user32.lib gdi32.lib shell32.lib comctl32.lib
    if errorlevel 1 (pause & exit /b 1)
    echo [OK] ThermalManagerC.exe ready!
    pause
    exit /b 0
)
echo [ERROR] Install MinGW (gcc) or Visual Studio C++ (cl), or push to GitHub Actions.
pause
