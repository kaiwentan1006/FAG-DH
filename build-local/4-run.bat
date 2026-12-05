@echo off
rem Starts the built client with its own data folder, so it never shares
rem tdata with an installed official DHgram / Telegram Desktop.
rem Usage: 4-run.bat [Release^|Debug]   (default Release)
rem Set DH_DATA_DIR beforehand to use another data folder.

setlocal
set "DH_CONFIG=%~1"
if not defined DH_CONFIG set "DH_CONFIG=Release"

set "DH_EXE=%~dp0..\out\%DH_CONFIG%\dhgram.exe"
if not exist "%DH_EXE%" (
    echo [run] %DH_EXE% not found, run 3-build.bat %DH_CONFIG% first.
    exit /b 1
)

if not defined DH_DATA_DIR set "DH_DATA_DIR=%~dp0..\out\data"
if not exist "%DH_DATA_DIR%" mkdir "%DH_DATA_DIR%"
for %%i in ("%DH_DATA_DIR%") do set "DH_DATA_DIR=%%~fi"

start "" "%DH_EXE%" -workdir "%DH_DATA_DIR%"
