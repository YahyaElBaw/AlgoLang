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

$hash = (Get-FileHash -Path $OutExe -Algorithm SHA256).Hash.ToUpperInvariant()
$Utf8NoBom = New-Object System.Text.UTF8Encoding($false)

# Write docs/downloads/version.json for the built-in Studio one-click updater
$ManifestPath = Join-Path $OutDir "version.json"
$ManifestObj = [ordered]@{
    version = $Version
    sha256 = $hash
    downloadUrl = "https://yahyaelbaw.github.io/AlgoLang/downloads/AlgoLang-Studio-Setup.exe"
}
[System.IO.File]::WriteAllText($ManifestPath, ($ManifestObj | ConvertTo-Json -Depth 4), $Utf8NoBom)

# Keep docs/index.html SHA-256 display in sync automatically
$DocsHtml = Join-Path $Root "docs\index.html"
if (Test-Path $DocsHtml) {
    $HtmlText = [System.IO.File]::ReadAllText($DocsHtml, $Utf8NoBom)
    $UpdatedHtml = [regex]::Replace($HtmlText, '(<code id="setupSha256">)[A-Fa-f0-9]+(</code>)', "`${1}$hash`$2")
    if ($UpdatedHtml -cne $HtmlText) {
        [System.IO.File]::WriteAllText($DocsHtml, $UpdatedHtml, $Utf8NoBom)
    }
}

Get-Item $OutExe | Select-Object Name, Length
Write-Host "SETUP_SHA256=$hash"
