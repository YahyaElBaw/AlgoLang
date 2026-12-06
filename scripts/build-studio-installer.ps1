# Builds docs/downloads/AlgoLang-Studio-Setup.exe using NSIS (makensis.exe).
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$Version = (Get-Content -Raw (Join-Path $Root "VERSION")).Trim()

$Makensis = Get-Command makensis.exe -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source -ErrorAction SilentlyContinue
if (-not $Makensis) {
    $Candidates = @(
        "$env:LOCALAPPDATA\tauri\NSIS\makensis.exe",
        "$env:LOCALAPPDATA\tauri\NSIS\nsis-3.13\makensis.exe",
        "C:\Program Files (x86)\NSIS\makensis.exe"
    )
    $Makensis = $Candidates | Where-Object { Test-Path $_ } | Select-Object -First 1
}
if (-not $Makensis) {
    throw "makensis.exe not found."
}

$OutDir = Join-Path $Root "docs\downloads"
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$OutExe = Join-Path $OutDir "AlgoLang-Studio-Setup.exe"

& $Makensis `
    "/DVERSION=$Version" `
    "/DSRC_ROOT=$Root" `
    "/DOUT_FILE=$OutExe" `
    (Join-Path $Root "scripts\studio-installer.nsi")

if ($LASTEXITCODE -ne 0) {
    throw "makensis failed with exit code $LASTEXITCODE"
}

Get-Item $OutExe | Select-Object Name, Length
