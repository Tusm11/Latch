@echo off
rem Build Latch Settings host.
rem First run downloads webview.h + WebView2 SDK into vendor/ (~3 MB).
rem Subsequent runs skip the downloads and go straight to compile.
rem
rem Requires: x64 Native Tools Command Prompt for VS 2022.

setlocal enabledelayedexpansion
cd /d "%~dp0"

if not exist vendor\ mkdir vendor

rem --- webview.h (single-file, v0.10.0) ---
if not exist vendor\webview.h (
    echo Downloading webview.h ...
    curl -L -s -o vendor\webview.h ^
        https://raw.githubusercontent.com/webview/webview/0.10.0/webview.h
    if errorlevel 1 (
        echo Failed to download webview.h. Check your network.
        exit /b 1
    )
)

rem --- WebView2 SDK (NuGet .nupkg is just a zip) ---
if not exist vendor\webview2\build\native\include\WebView2.h (
    echo Downloading WebView2 SDK ...
    curl -L -s -o vendor\webview2.zip ^
        https://www.nuget.org/api/v2/package/Microsoft.Web.WebView2/1.0.2535.41
    if errorlevel 1 (
        echo Failed to download WebView2 SDK.
        exit /b 1
    )
    mkdir vendor\webview2 >nul 2>&1
    tar -xf vendor\webview2.zip -C vendor\webview2
    if errorlevel 1 (
        echo Failed to extract WebView2 SDK.
        exit /b 1
    )
    del vendor\webview2.zip
)

set SDK_INC=vendor\webview2\build\native\include
set SDK_LIB=vendor\webview2\build\native\x64

rem /TP        : compile as C++
rem /EHsc      : standard C++ exception handling (webview.h uses exceptions)
rem /DUNICODE /D_UNICODE : wchar_t APIs
rem /DWEBVIEW_EDGE : use the WebView2 backend
rem /std:c++17 : webview.h uses C++17 features

echo Compiling ...
cl /nologo /W3 /O2 /MD /EHsc /TP /std:c++17 ^
    /DUNICODE /D_UNICODE /DWEBVIEW_EDGE ^
    /Ivendor /I"%SDK_INC%" ^
    main.cpp ^
    /link ^
    /LIBPATH:"%SDK_LIB%" ^
    user32.lib shell32.lib shlwapi.lib ole32.lib advapi32.lib version.lib ^
    WebView2LoaderStatic.lib ^
    /SUBSYSTEM:WINDOWS ^
    /OUT:latch-settings.exe

if errorlevel 1 (
    echo.
    echo BUILD FAILED.
    exit /b 1
)

echo.
echo Built latch-settings.exe.
echo Run with: latch-settings.exe
echo (Make sure settings-ui\dist\index.html exists -- run "npm run build" in settings-ui first.)
