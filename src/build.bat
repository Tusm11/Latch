@echo off
rem Build Latch core (windowless -- shows a tray icon, no console).
rem Run from x64 Native Tools Command Prompt for VS 2022.

setlocal
cd /d "%~dp0"

cl /nologo /W3 /O2 /MD /std:c11 ^
    main.c input.c hooks.c zones.c calib.c actions.c layout.c ^
    user32.lib hid.lib shell32.lib shlwapi.lib advapi32.lib ^
    /link /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup ^
    /OUT:latch.exe

if errorlevel 1 (
    echo.
    echo BUILD FAILED.
    exit /b 1
)

echo.
echo Built latch.exe (windowless). Run it, then look for the tray icon.
echo stdout/stderr is redirected to latch.log next to the exe.
