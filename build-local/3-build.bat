@echo off
rem Builds dhgram.exe. Usage: 3-build.bat [Release^|Debug]   (default Release)

setlocal
call "%~dp0env.bat" || exit /b 1

set "DH_CONFIG=%~1"
if not defined DH_CONFIG set "DH_CONFIG=Release"

if not exist "%DH_REPO%\out\CMakeCache.txt" (
    echo [build] Not configured yet, run 2-configure.bat first.
    exit /b 1
)

cmake --build "%DH_REPO%\out" --config %DH_CONFIG% --target Telegram --parallel
exit /b %errorlevel%
