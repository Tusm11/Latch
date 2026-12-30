@echo off
rem Build Latch Map. Run from the x64 Native Tools Command Prompt for VS 2022.

setlocal
cd /d "%~dp0"

cl /nologo /W3 /O2 /MD /std:c11 ^
    main.c ^
    user32.lib gdi32.lib ^
    /Fe:latch_map.exe

if errorlevel 1 (
    echo.
    echo BUILD FAILED.
    exit /b 1
)

echo.
echo Built latch_map.exe.
