@echo off
setlocal

REM ================================================================
REM  AIUsageMeter - release build + tests + MSIX for the Microsoft Store
REM  (docs/08-store-release.md). Also run by Store Release Manager
REM  (D:\Work\PMI\MicrosoftStoreReleaseManager), which bumps the
REM  PACKAGE_VERSION line below, runs this file, uploads the MSIX from
REM  FINAL_DIR, then commits and tags v<version>.
REM
REM  Usage:   Build.cmd
REM  Run as Administrator to also run the Windows App Certification Kit.
REM
REM  VERSION: Major.Minor.Build.0 (the Store requires the last part = 0).
REM ================================================================
set "PACKAGE_VERSION=1.0.0.0"

REM Every intermediate file (CMake build, staging, raw msix, WACK report) lives in BUILD_ROOT,
REM outside the repo; the final package is copied to FINAL_DIR. Delete BUILD_ROOT at any time.
REM BUILD_ROOT must match binaryDir in Win\CMakePresets.json (<repo>\..\Build\AIUsageMeter).
set "BUILD_ROOT=D:\Work\Build\AIUsageMeter"
set "FINAL_DIR=D:\Work\Build\MSIX"
set "APP_DIR=%BUILD_ROOT%\release\src\"
set "PACKAGE_PATH=%BUILD_ROOT%\msix\out\AIUsageMeter_%PACKAGE_VERSION%_x64.msix"
set "FINAL_PATH=%FINAL_DIR%\AIUsageMeter_%PACKAGE_VERSION%_x64.msix"
set "WACK_REPORT=%BUILD_ROOT%\msix\out\AIUsageMeter_%PACKAGE_VERSION%_WACK.xml"

set "APPCERT=%ProgramFiles(x86)%\Windows Kits\10\App Certification Kit\appcert.exe"
set "RUN_WACK=1"
fltmc >nul 2>&1
if errorlevel 1 (
    set "RUN_WACK=0"
    echo [INFO] Not elevated: building the MSIX without WACK.
)

REM 0. Close a running aum.exe so the linker can overwrite it.
taskkill /f /im aum.exe >nul 2>&1

REM 1. Release build (size-optimized) + unit tests.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0..\scripts\build.ps1" -Preset release
if errorlevel 1 (
    echo [FAILED] Release build or tests failed.
    exit /b 1
)

REM 2. Store screenshot: drawn from code with demo data, only when missing (python + Pillow).
if not exist "%~dp0MainEn.png" (
    python "%~dp0..\scripts\make_screenshot.py"
    if errorlevel 1 (
        echo [FAILED] Could not draw MainEn.png.
        exit /b 1
    )
)

REM 3. MSIX.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Package.ps1" -Version %PACKAGE_VERSION% -AppDir "%APP_DIR%." -BuildRoot "%BUILD_ROOT%" -OutFile "%PACKAGE_PATH%"
if errorlevel 1 (
    echo [FAILED] MSIX packaging failed.
    exit /b 1
)
if not exist "%FINAL_DIR%" mkdir "%FINAL_DIR%"
copy /y "%PACKAGE_PATH%" "%FINAL_DIR%\" >nul
if errorlevel 1 (
    echo [FAILED] Could not copy the MSIX to %FINAL_DIR%.
    exit /b 1
)
if exist "%BUILD_ROOT%\msix\Package" rmdir /s /q "%BUILD_ROOT%\msix\Package"

if "%RUN_WACK%"=="0" (
    echo.
    echo [OK] MSIX: %FINAL_PATH%
    echo [SKIPPED] WACK - run Build.cmd as Administrator to check the package.
    exit /b 0
)
if not exist "%APPCERT%" (
    echo [ERROR] appcert.exe not found - install the Windows App Certification Kit.
    exit /b 1
)

REM 4. Windows App Certification Kit (elevated only).
echo [WACK] Testing %PACKAGE_PATH%
if exist "%WACK_REPORT%" del /q "%WACK_REPORT%"
"%APPCERT%" reset >nul 2>&1
"%APPCERT%" test -appxpackagepath "%PACKAGE_PATH%" -reportoutputpath "%WACK_REPORT%"
if errorlevel 1 (
    echo [FAILED] WACK failed. Report: %WACK_REPORT%
    exit /b 1
)
REM WACK can exit 0 with warnings in the report: look at the Result/Status/Outcome fields.
powershell.exe -NoProfile -Command "$r = Get-Content -LiteralPath $env:WACK_REPORT -Raw; if ($r -match '(?i)(?:result|status|outcome)\s*=\s*[\x22\x27]\s*(?:warnings?|warn|fail(?:ed|ure)?|errors?)\s*[\x22\x27]') { exit 2 }"
if errorlevel 1 (
    echo [WARNING] The WACK report has warnings or failures: %WACK_REPORT%
    exit /b 1
)

echo.
echo [OK] MSIX: %FINAL_PATH%
echo [OK] WACK: %WACK_REPORT%
exit /b 0
