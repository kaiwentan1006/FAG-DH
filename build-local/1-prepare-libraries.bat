@echo off
rem Builds all third-party libraries (Qt, ffmpeg, OpenSSL, WebRTC, ...) into
rem %DH_BUILD_ROOT%\Libraries\win64 and tools into %DH_BUILD_ROOT%\ThirdParty.
rem Takes several hours the first time; later runs only rebuild what changed.
rem Extra arguments are passed to prepare.py (for example a single stage name).
rem A failed run is retried DH_RETRIES times, finished stages are not redone.

setlocal EnableDelayedExpansion
call "%~dp0env.bat" || exit /b 1

for /l %%a in (1,1,%DH_RETRIES%) do (
    echo [prepare] Attempt %%a of %DH_RETRIES%
    rem A gpg-agent left by a failed attempt locks files of the msys64 stage.
    powershell -NoProfile -Command "Get-CimInstance Win32_Process | Where-Object { $_.ExecutablePath -like '%DH_BUILD_ROOT%\ThirdParty\msys64\*' } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force }"
    call "%DH_REPO%\Telegram\build\prepare\win.bat" silent %*
    if !errorlevel! equ 0 (
        echo [prepare] All libraries are ready.
        exit /b 0
    )
)
echo [prepare] Failed after %DH_RETRIES% attempts, see the output above.
exit /b 1
