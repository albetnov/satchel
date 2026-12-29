# Deploy Satchel for Windows from the CMake install tree.
#
# Usage (from the repo root, in a Developer PowerShell / vcvars prompt):
#   .\packaging\windows\deploy.ps1 [-BuildDir build\release] [-DestDir dist] [-Config Release]
#
# The install rules generate Qt deployment (windeployqt), install non-Qt
# runtime dependencies, and verify that every installed binary resolves its
# dependencies. Use release-windows for distributable packages.
param(
    [string]$BuildDir = "build\release",
    [string]$DestDir = "dist",
    [string]$Config = ""
)

$ErrorActionPreference = "Stop"

if (-not (Test-Path (Join-Path $BuildDir "CMakeCache.txt"))) {
    throw "Not configured: $BuildDir (run 'cmake --preset release-windows' first)"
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
