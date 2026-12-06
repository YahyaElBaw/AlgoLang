# Bumps or syncs AlgoLang semantic version across VERSION, editor/vscode-algo/package.json,
# docs/index.html, and README.md.
param(
    [ValidateSet("patch", "minor", "major", "sync")]
    [string]$Mode = "patch"
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$VersionFile = Join-Path $Root "VERSION"

if (-not (Test-Path $VersionFile)) {
    "1.1.0" | Set-Content -Encoding Ascii $VersionFile
}

$cur = (Get-Content -Raw $VersionFile).Trim()
$parts = $cur.Split('.')
$major = [int]$parts[0]
$minor = [int]$parts[1]
$patch = [int]$parts[2]

switch ($Mode) {
    "patch" { $patch++ }
    "minor" { $minor++; $patch = 0 }
    "major" { $major++; $minor = 0; $patch = 0 }
    "sync"  { }
}

$new = "$major.$minor.$patch"
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
[System.IO.File]::WriteAllText($VersionFile, "$new`n", $utf8NoBom)

function Update-RegexFile([string]$Path, [hashtable[]]$Replacements) {
    if (-not (Test-Path $Path)) { return }
    $content = [System.IO.File]::ReadAllText($Path, $utf8NoBom)
    $updated = $content
    foreach ($r in $Replacements) {
        $updated = [regex]::Replace($updated, $r.Pattern, $r.Value)
    }
    if ($updated -cne $content) {
        [System.IO.File]::WriteAllText($Path, $updated, $utf8NoBom)
    }
}

Update-RegexFile (Join-Path $Root "editor\vscode-algo\package.json") @(
    @{ Pattern = '"version"\s*:\s*"\d+\.\d+\.\d+"'; Value = "`"version`": `"$new`"" }
)

Update-RegexFile (Join-Path $Root "docs\index.html") @(
    @{ Pattern = 'title="AlgoLang v\d+\.\d+\.\d+"'; Value = "title=`"AlgoLang v$new`"" },
    @{ Pattern = '(<span class="dot" aria-hidden="true"></span>\s*)v\d+\.\d+\.\d+'; Value = "`${1}v$new" },
    @{ Pattern = 'algolang-\d+\.\d+\.\d+\.vsix'; Value = "algolang-$new.vsix" }
)

Update-RegexFile (Join-Path $Root "README.md") @(
    @{ Pattern = 'algolang-\d+\.\d+\.\d+\.vsix'; Value = "algolang-$new.vsix" }
)

Update-RegexFile (Join-Path $Root "ide\package.json") @(
    @{ Pattern = '"version"\s*:\s*"\d+\.\d+\.\d+"'; Value = "`"version`": `"$new`"" }
)

Update-RegexFile (Join-Path $Root "ide\src-tauri\tauri.conf.json") @(
    @{ Pattern = '"version"\s*:\s*"\d+\.\d+\.\d+"'; Value = "`"version`": `"$new`"" }
)

Update-RegexFile (Join-Path $Root "ide\src-tauri\Cargo.toml") @(
    @{ Pattern = '(?m)^version\s*=\s*"\d+\.\d+\.\d+"'; Value = "version = `"$new`"" }
)

Write-Output $new
