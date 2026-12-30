@echo off
rem Build Spike A. Run from "x64 Native Tools Command Prompt for VS 2022"
rem (or any dev prompt where cl.exe is on PATH).

setlocal
cd /d "%~dp0"

cl /nologo /W3 /O2 /MD /std:c11 main.c user32.lib hid.lib /Fe:spike_a.exe
if errorlevel 1 (
    echo.
    echo BUILD FAILED.
    exit /b 1
)

echo.
echo Built spike_a.exe. Run it and touch your trackpad.
