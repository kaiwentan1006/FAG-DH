@echo off
rem Checks out every git submodule at the commit pinned by the repository.
rem Interrupted clones are resumed, the whole step is retried DH_RETRIES times.

setlocal EnableDelayedExpansion
call "%~dp0env.bat" || exit /b 1

cd /d "%DH_REPO%"
for /l %%a in (1,1,%DH_RETRIES%) do (
    echo [sources] Attempt %%a of %DH_RETRIES%
    git submodule sync --recursive >nul
    git submodule update --init --recursive --jobs 4
    if !errorlevel! equ 0 (
        echo [sources] All submodules are checked out.
        call :apply_patches || exit /b 1
        exit /b 0
    )
)
echo [sources] Failed after %DH_RETRIES% attempts, see the output above.
exit /b 1

rem DHgram changes to the submodules, one patch per submodule:
rem patches\lib_webview.patch is applied in Telegram\lib_webview.
:apply_patches
for %%p in ("%~dp0patches\*.patch") do (
    set "DH_PATCH_DIR=%DH_REPO%\Telegram\%%~np"
    git -C "!DH_PATCH_DIR!" apply --reverse --check "%%~fp" >nul 2>&1
    if !errorlevel! equ 0 (
        echo [sources] %%~nxp is already applied.
    ) else (
        git -C "!DH_PATCH_DIR!" apply --whitespace=nowarn "%%~fp"
        if !errorlevel! neq 0 (
            echo [sources] Could not apply %%~nxp, see the output above.
            exit /b 1
        )
        echo [sources] Applied %%~nxp.
    )
)
exit /b 0
