# Deploy Satchel for Windows from the CMake install tree.
#
# Usage (from the repo root, in a Developer PowerShell / vcvars prompt):
#   .\packaging\windows\deploy.ps1 [-BuildDir build\release] [-DestDir dist] [-Config Release] [-QtBin <path>]
#
# The install rules generate Qt deployment (windeployqt), install non-Qt
# runtime dependencies, and verify that every installed binary resolves its
# dependencies. Use release-windows for distributable packages.
param(
    [string]$BuildDir = "build\release",
    [string]$DestDir = "dist",
    [string]$Config = "",
    [string]$QtBin = ""
)

$ErrorActionPreference = "Stop"

if (-not (Test-Path (Join-Path $BuildDir "CMakeCache.txt"))) {
    throw "Not configured: $BuildDir (run 'cmake --preset release-windows' first)"
}

if ($QtBin) {
    $QtBin = [System.IO.Path]::GetFullPath($QtBin)
    if (-not (Test-Path (Join-Path $QtBin "windeployqt.exe"))) {
        throw "windeployqt.exe not found in -QtBin: $QtBin"
    }
    $env:PATH = "$QtBin;$env:PATH"
}

# Qt's deploy support requires an absolute prefix (a relative --prefix leaves
# QT_DEPLOY_PREFIX relative and breaks qt.conf generation).
if (-not [System.IO.Path]::IsPathRooted($DestDir)) {
    $DestDir = [System.IO.Path]::GetFullPath((Join-Path (Get-Location).Path $DestDir))
}
if ($DestDir -eq (Get-Location).Path -or
    $DestDir -eq [System.IO.Path]::GetPathRoot($DestDir)) {
    throw "Refusing to clean unsafe -DestDir: $DestDir"
}
if (Test-Path -LiteralPath $DestDir) {
    Write-Host "Cleaning $DestDir"
    Remove-Item -LiteralPath $DestDir -Recurse -Force
}

$installArgs = @("--install", $BuildDir, "--prefix", $DestDir)
if ($Config) {
    $installArgs += @("--config", $Config)
}
& cmake @installArgs
if ($LASTEXITCODE -ne 0) {
    throw "cmake --install failed ($LASTEXITCODE)"
}

Write-Host "OK: $DestDir installed from $BuildDir"
