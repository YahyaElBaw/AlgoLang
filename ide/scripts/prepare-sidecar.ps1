# Copies compiled Algo binaries and icons into ide/src-tauri/ so `ide/` can bundle standalone.
param(
    [string]$TargetTriple = ""
)

$ErrorActionPreference = "Stop"
$IdeDir = Split-Path -Parent $PSScriptRoot
$RepoRoot = Split-Path -Parent $IdeDir
$BuildDir = Join-Path $RepoRoot "build"
$TauriDir = Join-Path $IdeDir "src-tauri"
$BinDir = Join-Path $TauriDir "binaries"
$IconsOut = Join-Path $TauriDir "icons"

if (-not $TargetTriple) {
    $rustc = Get-Command rustc -ErrorAction SilentlyContinue
    if ($rustc) {
        $vv = & $rustc.Source -vV
        $hostLine = $vv | Where-Object { $_ -like "host:*" } | Select-Object -First 1
        if ($hostLine) { $TargetTriple = ($hostLine -replace '^host:\s*', '').Trim() }
    }
    if (-not $TargetTriple) { $TargetTriple = "x86_64-pc-windows-gnu" }
}

if (-not (Test-Path (Join-Path $BuildDir "algo.exe")) -or -not (Test-Path (Join-Path $BuildDir "algoc.exe"))) {
    throw "Compiled binaries not found in $BuildDir. Build the compiler at repo root first (`cmake --build build -j`)."
}

New-Item -ItemType Directory -Force -Path $BinDir | Out-Null
New-Item -ItemType Directory -Force -Path $IconsOut | Out-Null

Copy-Item -Force (Join-Path $BuildDir "algo.exe") (Join-Path $BinDir "algo-$TargetTriple.exe")
Copy-Item -Force (Join-Path $BuildDir "algoc.exe") (Join-Path $BinDir "algoc-$TargetTriple.exe")
if (Test-Path (Join-Path $BuildDir "libalgort.a")) {
    Copy-Item -Force (Join-Path $BuildDir "libalgort.a") (Join-Path $BinDir "libalgort.a")
}

$RepoIcons = Join-Path $RepoRoot "icons"
if (Test-Path (Join-Path $RepoIcons "algo.ico")) {
    Copy-Item -Force (Join-Path $RepoIcons "algo.ico") (Join-Path $IconsOut "icon.ico")
}
if (Test-Path (Join-Path $RepoIcons "algo.png")) {
    Copy-Item -Force (Join-Path $RepoIcons "algo.png") (Join-Path $IconsOut "icon.png")
}

Write-Host "Prepared sidecar binaries for $TargetTriple in $BinDir"
