# Build + test AIUsageMeter (Windows).
#   .\scripts\build.ps1                 # debug, chạy test
#   .\scripts\build.ps1 -Preset release
# Tự tìm Visual Studio (vswhere) và nạp môi trường MSVC x64, nên chạy được từ PowerShell thường.
param(
    [ValidateSet('debug', 'release')] [string] $Preset = 'debug',
    [switch] $NoTest
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) { throw 'Không tìm thấy Visual Studio có MSVC x64.' }
    $vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
    # vcvars64.bat tự gọi vswhere nên cần nó trong PATH.
    $env:PATH = "$(Split-Path $vswhere);$env:PATH"
    # Lấy biến môi trường sau khi chạy vcvars64.bat.
    $ErrorActionPreference = 'Continue'
    cmd /c "`"$vcvars`" >nul 2>&1 && set" | ForEach-Object {
        if ($_ -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] }
    }
    $ErrorActionPreference = 'Stop'
    if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) { throw 'Nạp môi trường MSVC thất bại.' }
    # CMake/Ninja đi kèm Visual Studio.
    $cmakeDir = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake'
    $env:PATH = "$cmakeDir\CMake\bin;$cmakeDir\Ninja;$env:PATH"
}

Push-Location $root
try {
    cmake --preset $Preset
    if ($LASTEXITCODE) { throw 'configure failed' }
    cmake --build --preset $Preset
    if ($LASTEXITCODE) { throw 'build failed' }
    if (-not $NoTest) {
        ctest --preset $Preset
        if ($LASTEXITCODE) { throw 'tests failed' }
    }
} finally {
    Pop-Location
}
