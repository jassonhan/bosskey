@echo off
title BossKey Build
echo ============================================
echo   BossKey - Build Script
echo ============================================
echo.

set DEVCPP_GPP=C:\Program Files (x86)\Embarcadero\Dev-Cpp\TDM-GCC-64\bin\g++.exe

REM --- try Dev-C++ TDM-GCC ---
if exist "%DEVCPP_GPP%" (
    echo [*] Found Dev-C++ TDM-GCC 9.2.0 x64
    echo [*] Compiling ...
    "%DEVCPP_GPP%" -O2 -municode -mwindows -static BossKey.cpp -o BossKey.exe -luser32 -lshell32 -ladvapi32 -lpsapi
    if errorlevel 1 goto :FAIL
    goto :OK
)

REM --- try MSVC cl ---
where cl >nul 2>&1
if %errorlevel%==0 (
    echo [*] Found MSVC cl.exe
    echo [*] Compiling ...
    cl /nologo /EHsc /O2 /W3 /D_UNICODE /DUNICODE /D_WIN32_WINNT=0x0601 BossKey.cpp /link /SUBSYSTEM:WINDOWS /OUT:BossKey.exe user32.lib shell32.lib advapi32.lib psapi.lib
    if errorlevel 1 goto :FAIL
    goto :OK
)

REM --- try PATH g++ ---
where g++ >nul 2>&1
if %errorlevel%==0 (
    echo [*] Found MinGW g++ in PATH
    echo [*] Compiling ...
    g++ -O2 -municode -mwindows -static BossKey.cpp -o BossKey.exe -luser32 -lshell32 -ladvapi32 -lpsapi
    if errorlevel 1 goto :FAIL
    goto :OK
)

echo [ERROR] No C++ compiler found
echo Install Dev-C++, Visual Studio, or MinGW-w64
goto :END

:OK
echo.
echo ============ Build OK ============
if exist BossKey.exe dir BossKey.exe | find ".exe"
echo Run BossKey.exe to start
echo config.ini auto-generated on first run
goto :END

:FAIL
echo.
echo ============ Build FAILED ============

:END
pause
