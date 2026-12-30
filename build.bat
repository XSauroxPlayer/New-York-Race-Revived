@echo off
rem Builds wrapper\build\out\Release\d3d8.dll (32-bit) and launcher\build\Release\NYRaceRevived.exe and copies them
rem into game\ (made by tools\build.py), with the default NYRaceRevived.ini if there is none.
rem Needs Visual Studio 2022 with the C++ desktop tools.
setlocal
set "CMAKE=%ProgramFiles%\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "%CMAKE%" set CMAKE=cmake
cd /d "%~dp0"
if not exist wrapper\build\CMakeCache.txt (
    "%CMAKE%" -S wrapper -B wrapper\build -A Win32 || exit /b 1
)
"%CMAKE%" --build wrapper\build --config Release -- /m:4 /v:minimal || exit /b 1
if not exist launcher\build\nyrace.ico if exist game\NYR.exe python tools\icon.py game\NYR.exe launcher\build\nyrace.ico
if not exist launcher\build\CMakeCache.txt (
    "%CMAKE%" -S launcher -B launcher\build -A Win32 || exit /b 1
)
"%CMAKE%" --build launcher\build --config Release -- /m:4 /v:minimal || exit /b 1
if exist game\NYR.exe (
    copy /y wrapper\build\out\Release\d3d8.dll game\ >nul
    copy /y launcher\build\Release\NYRaceRevived.exe game\ >nul
    if not exist game\NYRaceRevived.ini copy /y wrapper\NYRaceRevived.ini game\ >nul
    echo game\d3d8.dll and the launcher updated
) else (
    echo game\ not built yet: run python tools\build.py with the disc image
)
