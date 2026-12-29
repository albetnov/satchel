# Deploy Satchel for Windows: runs windeployqt, then copies Qt's qwebp image
# plugin and the WebP runtime it loads by name (libwebp.dll, libwebpmux.dll,
# libwebpdemux.dll, plus libsharpyuv.dll which libwebp.dll itself imports).
# windeployqt does NOT ship libwebp -- without these copies Discovery/FOMOD
# WebP images fail at runtime.
# NOTE: qwebp.dll ships with the optional "Qt Image Formats" addon; if your
# Qt install lacks it, install that component via MaintenanceTool first.
#
# Usage (from the repo root, in a Developer PowerShell / vcvars prompt):
#   .\packaging\windows\deploy.ps1 [-SourceDir <bin>] [-DestDir <dist>] [-QtBin <path>]
# The exe's build configuration (Debug vs Release) is auto-detected from its
# Qt imports so windeployqt deploys matching *d.dll / release DLLs. Debug
# builds need Qt's debug libraries installed (they ship with the MSVC Qt kit).
param(
    [string]$SourceDir = "bin",
    [string]$DestDir = "dist",
    [string]$QtBin = ""
)

$ErrorActionPreference = "Stop"

if (-not $QtBin) {
    $cmd = Get-Command windeployqt -ErrorAction SilentlyContinue
    if ($cmd) { $QtBin = Split-Path $cmd.Source }
}
if (-not $QtBin -or -not (Test-Path (Join-Path $QtBin "windeployqt.exe"))) {
    throw "windeployqt.exe not found. Pass -QtBin <Qt bin dir> (e.g. C:\Qt\6.8.3\msvc2022_64\bin)."
}

$exe = Join-Path $SourceDir "satchel.exe"
if (-not (Test-Path $exe)) { throw "Not found: $exe (build first: cmake --preset dev-windows or release-windows)" }

# Detect Debug vs Release from the exe's Qt imports (Qt6Cored.dll => Debug).
# windeployqt must deploy the matching flavor or the exe fails to launch with
# missing *d.dll errors. dumpbin /DEPENDENTS is the reliable source; fall
# back to a byte scan for the debug import name if dumpbin is unavailable.
$isDebug = $false
$dumpbin = Get-Command dumpbin -ErrorAction SilentlyContinue
if ($dumpbin) {
    $deps = & $dumpbin.Source /DEPENDENTS $exe 2>$null | Out-String
    $isDebug = ($deps -match "Qt6Core[dD]\.dll")
} else {
    $bytes = [System.IO.File]::ReadAllBytes($exe)
    $isDebug = ([System.Text.Encoding]::ASCII.GetString($bytes) -match "Qt6Cored\.dll")
}
$configFlag = if ($isDebug) { "--debug" } else { "--release" }
if ($isDebug) {
    Write-Warning "Debug build detected (Qt6Cored.dll) -- deploying DEBUG Qt DLLs (*d.dll). For a distributable package build with release-windows."
}

New-Item -ItemType Directory -Force -Path $DestDir | Out-Null
Copy-Item $exe (Join-Path $DestDir "satchel.exe") -Force
# QtKeychain runtime: linked directly by the exe for OS keychain access.
# Copy it before windeployqt so its dependency scan finds it beside the exe.
$keychainDlls = @()
foreach ($dir in @("build\release\vcpkg_installed\x64-windows-release\bin", "build\release\vcpkg_installed\x64-windows\bin", "build\dev\vcpkg_installed\x64-windows\bin", "vcpkg_installed\x64-windows-release\bin", "vcpkg_installed\x64-windows\bin", "build\release\bin", "build\dev\bin", $SourceDir, $QtBin)) {
    if ($dir -and (Test-Path $dir)) {
        $keychainDlls += Get-ChildItem $dir -Filter "*Keychain*.dll" -ErrorAction SilentlyContinue
    }
}
$keychainDlls = $keychainDlls | Sort-Object FullName -Unique
if (-not $keychainDlls) {
    throw "*Keychain*.dll not found in the build tree, $SourceDir, or $QtBin. Configure with QtKeychain installed or let CMake fetch it."
}
foreach ($dll in $keychainDlls) {
    Copy-Item $dll.FullName $DestDir -Force
    Write-Host "copied $($dll.Name)"
}
if (-not (Get-ChildItem $DestDir -Filter "*Keychain*.dll" -ErrorAction SilentlyContinue)) {
    throw "*Keychain*.dll missing after copy -- the exe needs it for OS keychain access."
}
& (Join-Path $QtBin "windeployqt.exe") $configFlag --compiler-runtime --no-translations `
    --qmldir src/app (Join-Path $DestDir "satchel.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed ($LASTEXITCODE)" }

# Fail loudly if the exe's Qt flavor wasn't actually deployed (e.g. debug DLLs
# missing from the Qt install) instead of leaving a dist/ that won't launch.
foreach ($name in @("Qt6Core$($(if ($isDebug) {'d'}))", "Qt6Gui$($(if ($isDebug) {'d'}))")) {
    if (-not (Test-Path (Join-Path $DestDir "$name.dll"))) {
        throw "$name.dll missing after windeployqt $configFlag -- your Qt install may lack debug libraries (install the MSVC debug kit) or the build flavor mismatches."
    }
}

# Qt's qwebp plugin itself (ships with the optional Qt Image Formats addon).
# windeployqt copies it only if present in the Qt install; copy explicitly so
# a missing addon fails loudly here instead of silently at runtime.
$qwebpSrc = Join-Path (Split-Path $QtBin) "plugins\imageformats\qwebp.dll"
if (-not (Test-Path $qwebpSrc)) {
    throw "qwebp.dll not found at $qwebpSrc -- install the Qt Image Formats addon (MaintenanceTool) or pass -QtBin."
}
New-Item -ItemType Directory -Force -Path (Join-Path $DestDir "imageformats") | Out-Null
Copy-Item $qwebpSrc (Join-Path $DestDir "imageformats\qwebp.dll") -Force
Write-Host "copied imageformats\qwebp.dll"

# libarchive runtime: the exe directly imports archive.dll (linked, not
# plugin-loaded), which windeployqt does not ship. archive.dll itself imports
# its codec libraries -- copy the whole set from the same vcpkg bin dir or
# launch fails one DLL at a time (z.dll, bz2.dll, ...). Names are the vcpkg
# MSVC spellings (zlib 1.3.2+ ships z.dll, not zlib1.dll). This project's
# libarchive features (vcpkg.json: bzip2/lz4/lzma/xar/zstd, defaults off) do
# NOT pull iconv-2.dll/libxml2.dll -- do not re-add them to the required set;
# generic libarchive builds that enable them are a different configuration.
# vcpkg manifest mode installs under the build tree (build\*\vcpkg_installed),
# not the repo root -- search there first.
$archiveDlls = @()
foreach ($dir in @("build\release\vcpkg_installed\x64-windows-release\bin", "build\release\vcpkg_installed\x64-windows\bin", "build\dev\vcpkg_installed\x64-windows\bin", "vcpkg_installed\x64-windows-release\bin", "vcpkg_installed\x64-windows\bin", $SourceDir, $QtBin)) {
    if ($dir -and (Test-Path (Join-Path $dir "archive.dll"))) {
        foreach ($n in @("archive.dll", "z.dll", "bz2.dll", "liblzma.dll", "lz4.dll", "zstd.dll")) {
            if (Test-Path (Join-Path $dir $n)) { $archiveDlls += Join-Path $dir $n }
        }
        break
    }
}
if (-not $archiveDlls) {
    throw "archive.dll not found in vcpkg_installed, $SourceDir, or $QtBin. Run 'vcpkg install' (vcpkg.json includes libarchive) so archive.dll lands in vcpkg_installed\x64-windows*\bin."
}
foreach ($dll in $archiveDlls) {
    Copy-Item $dll $DestDir -Force
    Write-Host "copied $(Split-Path $dll -Leaf)"
}
foreach ($name in @("archive.dll", "z.dll", "bz2.dll", "liblzma.dll", "lz4.dll", "zstd.dll")) {
    if (-not (Test-Path (Join-Path $DestDir $name))) {
        throw "$name missing after copy -- archive.dll's import chain needs it at runtime."
    }
}

# libwebp runtime for qwebp.dll. qwebp.dll imports plain libwebp.dll /
# libwebpmux.dll / libwebpdemux.dll (no version suffix -- vcpkg/MSVC naming),
# and libwebp.dll itself imports libsharpyuv.dll. Search every plausible
# location: vcpkg manifest dirs (build tree first), the build bin dir, Qt bin dir.
$webpDlls = @()
foreach ($dir in @("build\release\vcpkg_installed\x64-windows-release\bin", "build\release\vcpkg_installed\x64-windows\bin", "build\dev\vcpkg_installed\x64-windows\bin", "vcpkg_installed\x64-windows-release\bin", "vcpkg_installed\x64-windows\bin", $SourceDir, $QtBin)) {
    if ($dir -and (Test-Path $dir)) {
        foreach ($pat in @("libwebp*.dll", "libwebpmux*.dll", "libwebpdemux*.dll", "libsharpyuv*.dll", "libwebpdecoder*.dll")) {
            $webpDlls += Get-ChildItem $dir -Filter $pat -ErrorAction SilentlyContinue
        }
    }
}
$webpDlls = $webpDlls | Sort-Object FullName -Unique
if (-not $webpDlls) {
    throw "libwebp*.dll not found in vcpkg_installed, $SourceDir, or $QtBin. Run 'vcpkg install' (vcpkg.json includes libwebp) so libwebp.dll lands in vcpkg_installed\x64-windows*\bin."
}
foreach ($dll in $webpDlls) {
    Copy-Item $dll.FullName $DestDir -Force
    Write-Host "copied $($dll.Name)"
}
foreach ($name in @("libwebp.dll", "libwebpmux.dll", "libwebpdemux.dll", "libsharpyuv.dll")) {
    if (-not (Test-Path (Join-Path $DestDir $name))) {
        throw "$name missing after copy -- qwebp.dll's import chain needs it at runtime."
    }
}

# Qt's SQLite driver is plugin-loaded at runtime; windeployqt normally ships
# it when Qt6Sql is linked, but fail loudly if it is missing.
$qsqliteDest = Join-Path $DestDir "sqldrivers\qsqlite.dll"
if (-not (Test-Path $qsqliteDest)) {
    $qsqliteSrc = Join-Path (Split-Path $QtBin) "plugins\sqldrivers\qsqlite.dll"
    if (-not (Test-Path $qsqliteSrc)) {
        throw "qsqlite.dll not found at $qsqliteSrc -- install the Qt SQLite driver component."
    }
    New-Item -ItemType Directory -Force -Path (Join-Path $DestDir "sqldrivers") | Out-Null
    Copy-Item $qsqliteSrc $qsqliteDest -Force
    Write-Host "copied sqldrivers\qsqlite.dll"
}

Write-Host "OK: $DestDir\satchel.exe + archive.dll + qwebp plugin + SQLite driver + libwebp runtime + QtKeychain deployed."
