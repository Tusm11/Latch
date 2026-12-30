@echo off
setlocal
cd /d "%~dp0"

cl /nologo /W3 /O2 /MD /std:c11 main.c user32.lib /Fe:spike_b.exe
if errorlevel 1 (
    echo.
    echo BUILD FAILED.
    exit /b 1
)

echo.
echo Built spike_b.exe. Run it, then hold Right Ctrl.
