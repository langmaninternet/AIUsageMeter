# Packs aum.exe + Assets into an MSIX (docs/08-store-release.md). Called by Build.cmd after the release build and tests.
#   Package.ps1 -Version 1.0.1.0 -AppDir <folder with aum.exe> -BuildRoot <staging root> [-OutFile <path.msix>]
# Unsigned: the Store signs the package. For a local install test, sign it with a test certificate (see the doc).
param(
    [Parameter(Mandatory)] [string] $Version,
    [Parameter(Mandatory)] [string] $AppDir,
    [Parameter(Mandatory)] [string] $BuildRoot,
    [string] $OutFile
)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot

# The Store accepts only Major.Minor.Build.0 with Major >= 1.
if ($Version -notmatch '^[1-9]\d*\.\d+\.\d+\.0$') {
    throw "Microsoft Store needs a four-part version Major.Minor.Build.0 with Major >= 1 (e.g. 1.0.2.0). Got: $Version"
}
$exe = Join-Path $AppDir 'aum.exe'
if (-not (Test-Path $exe)) { throw "aum.exe not found: $exe" }

# Newest Windows SDK that has makeappx/makepri for x64.
$kits = "${env:ProgramFiles(x86)}\Windows Kits\10\bin"
$sdk = Get-ChildItem $kits -Directory -Filter '10.*' | Sort-Object { [version]$_.Name } -Descending |
    Where-Object { Test-Path (Join-Path $_.FullName 'x64\makeappx.exe') } | Select-Object -First 1
if (-not $sdk) { throw "makeappx.exe not found under $kits (install the Windows SDK)." }
$makeappx = Join-Path $sdk.FullName 'x64\makeappx.exe'
$makepri = Join-Path $sdk.FullName 'x64\makepri.exe'

$root = Join-Path $BuildRoot 'msix'
$stage = Join-Path $root 'Package'
$outDir = Join-Path $root 'out'
if (-not $OutFile) { $OutFile = Join-Path $outDir "AIUsageMeter_${Version}_x64.msix" }
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Force $stage, (Join-Path $stage 'Assets'), (Split-Path $OutFile) | Out-Null

Copy-Item $exe $stage
Copy-Item (Join-Path $here 'Assets\*.png') (Join-Path $stage 'Assets')

# Manifest with the package version.
[xml] $xml = Get-Content -Raw -Encoding UTF8 (Join-Path $here 'Package.appxmanifest')
$xml.Package.Identity.Version = $Version
$xml.Save((Join-Path $stage 'AppxManifest.xml'))

# resources.pri lets Windows pick the right scale-N / targetsize-N image for each Assets\<Name>.png.
$cfg = Join-Path $root 'priconfig.xml'
& $makepri createconfig /cf $cfg /dq en-US /pv 10.0.0 /o | Out-Null
if ($LASTEXITCODE) { throw 'makepri createconfig failed' }
# Drop <packaging> so makepri does not split resources.scale-N.pri out of the main file.
(Get-Content -Raw $cfg) -replace '(?s)\s*<packaging>.*?</packaging>', '' | Set-Content -Encoding UTF8 $cfg
& $makepri new /pr "$stage" /cf $cfg /mn (Join-Path $stage 'AppxManifest.xml') /of (Join-Path $stage 'resources.pri') /o | Out-Null
if ($LASTEXITCODE) { throw 'makepri new failed' }
Remove-Item $cfg

if (Test-Path $OutFile) { Remove-Item $OutFile -Force }
& $makeappx pack /d "$stage" /p $OutFile /o | Out-Null
if ($LASTEXITCODE) { throw 'makeappx pack failed' }
Write-Host "MSIX created: $OutFile"
