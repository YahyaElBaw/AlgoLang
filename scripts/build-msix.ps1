# Builds a Microsoft Store-ready .msix package for AlgoLang Studio using Windows SDK
# makeappx.exe and makepri.exe (downloaded automatically via Microsoft.Windows.SDK.BuildTools if missing).
param(
    [string]$IdentityName = "AlgoLang.AlgoLangStudio",
    [string]$Publisher = "CN=AlgoLang",
    [string]$PublisherDisplayName = "AlgoLang",
    [string]$OutFile = ""
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$Version3 = (Get-Content -Raw (Join-Path $Root "VERSION")).Trim()
$Version4 = "$Version3.0"

# Locate makeappx.exe and makepri.exe (either installed Windows 10/11 SDK or local NuGet cache)
$ToolCandidates = @(
    "$env:LOCALAPPDATA\AlgoLang\sdk-tools\bin\10.0.26100.0\x64",
    "C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64",
    "C:\Program Files (x86)\Windows Kits\10\bin\10.0.22621.0\x64",
    "C:\Program Files (x86)\Windows Kits\10\bin\10.0.22000.0\x64",
    "C:\Program Files (x86)\Windows Kits\10\bin\10.0.19041.0\x64"
)
$ToolsDir = $ToolCandidates | Where-Object { Test-Path (Join-Path $_ "makeappx.exe") } | Select-Object -First 1
if (-not $ToolsDir) {
    $SdkCache = "$env:LOCALAPPDATA\AlgoLang\sdk-tools"
    New-Item -ItemType Directory -Force -Path $SdkCache | Out-Null
    $Nupkg = Join-Path $SdkCache "Microsoft.Windows.SDK.BuildTools.zip"
    $CurlExe = if (Test-Path "C:\msys64\ucrt64\bin\curl.exe") { "C:\msys64\ucrt64\bin\curl.exe" } else { "curl.exe" }
    Write-Host "Fetching Microsoft.Windows.SDK.BuildTools..."
    & $CurlExe -L --fail -o $Nupkg "https://www.nuget.org/api/v2/package/Microsoft.Windows.SDK.BuildTools/10.0.26100.1742"
    if ($LASTEXITCODE -ne 0) { throw "Failed to download Microsoft.Windows.SDK.BuildTools" }
    Expand-Archive -Path $Nupkg -DestinationPath $SdkCache -Force
    $ToolsDir = Join-Path $SdkCache "bin\10.0.26100.0\x64"
}
$MakeAppx = Join-Path $ToolsDir "makeappx.exe"
$MakePri = Join-Path $ToolsDir "makepri.exe"

$ReleaseDir = Join-Path $Root "ide\src-tauri\target\release"
$StudioExe = Join-Path $ReleaseDir "algolang-studio.exe"
$WebViewDll = Join-Path $ReleaseDir "WebView2Loader.dll"
$AlgoBin = Join-Path $Root "ide\src-tauri\binaries\algo-x86_64-pc-windows-gnu.exe"
$AlgocBin = Join-Path $Root "ide\src-tauri\binaries\algoc-x86_64-pc-windows-gnu.exe"
$AlgoRt = Join-Path $Root "ide\src-tauri\binaries\libalgort.a"

foreach ($req in @($StudioExe, $WebViewDll, $AlgoBin, $AlgocBin, $AlgoRt)) {
    if (-not (Test-Path $req)) {
        throw "Required build artifact missing: $req. Run prepare-sidecar and tauri build --no-bundle first."
    }
}

$BundleMsixDir = Join-Path $ReleaseDir "bundle\msix"
$StageDir = Join-Path $BundleMsixDir "staging"
if (Test-Path $StageDir) { Remove-Item -Recurse -Force $StageDir }
New-Item -ItemType Directory -Force -Path $BundleMsixDir, $StageDir, (Join-Path $StageDir "Assets"), (Join-Path $StageDir "binaries") | Out-Null

# Stage executables and runtime libraries
Copy-Item -Force $StudioExe (Join-Path $StageDir "algolang-studio.exe")
Copy-Item -Force $WebViewDll (Join-Path $StageDir "WebView2Loader.dll")
Copy-Item -Force $AlgoBin (Join-Path $StageDir "algo.exe")
Copy-Item -Force $AlgocBin (Join-Path $StageDir "algoc.exe")
Copy-Item -Force $AlgoRt (Join-Path $StageDir "binaries\libalgort.a")

# Render Store-compliant PNG tile assets from icons/algo.png
$SrcPng = Join-Path $Root "icons\algo.png"
$AssetsDir = Join-Path $StageDir "Assets"
@'
import os, sys
from PIL import Image

src = Image.open(sys.argv[1]).convert("RGBA")
out_dir = sys.argv[2]

def save_square(size, name):
    im = src.resize((size, size), Image.Resampling.LANCZOS)
    im.save(os.path.join(out_dir, name), format="PNG")

def save_wide(w, h, name):
    canvas = Image.new("RGBA", (w, h), (30, 58, 138, 255))
    icon_sz = int(h * 0.68)
    emblem = src.resize((icon_sz, icon_sz), Image.Resampling.LANCZOS)
    canvas.paste(emblem, ((w - icon_sz) // 2, (h - icon_sz) // 2), emblem)
    canvas.save(os.path.join(out_dir, name), format="PNG")

save_square(50, "StoreLogo.png")
save_square(44, "Square44x44Logo.png")
save_square(24, "Square44x44Logo.targetsize-24_altform-unplated.png")
save_square(88, "Square44x44Logo.scale-200.png")
save_square(150, "Square150x150Logo.png")
save_square(300, "Square150x150Logo.scale-200.png")
save_wide(310, 150, "Wide310x150Logo.png")
'@ | python - $SrcPng $AssetsDir
if ($LASTEXITCODE -ne 0) { throw "Failed to generate MSIX PNG assets (requires Python Pillow)" }

# Render AppxManifest.xml
$TemplatePath = Join-Path $PSScriptRoot "msix\AppxManifest.xml.template"
$Manifest = (Get-Content -Raw -Encoding UTF8 $TemplatePath) `
    -replace '\{\{IDENTITY_NAME\}\}', $IdentityName `
    -replace '\{\{PUBLISHER\}\}', $Publisher `
    -replace '\{\{PUBLISHER_DISPLAY\}\}', $PublisherDisplayName `
    -replace '\{\{VERSION_4\}\}', $Version4
$Utf8NoBom = New-Object System.Text.UTF8Encoding($false)
[System.IO.File]::WriteAllText((Join-Path $StageDir "AppxManifest.xml"), $Manifest, $Utf8NoBom)

# Generate resources.pri via makepri.exe
$PriConfig = Join-Path $BundleMsixDir "priconfig.xml"
$PriOut = Join-Path $StageDir "resources.pri"
& $MakePri createconfig /cf $PriConfig /dq fr-FR /o | Out-Null
if ($LASTEXITCODE -ne 0) { throw "makepri createconfig failed" }
& $MakePri new /pr $StageDir /cf $PriConfig /mn (Join-Path $StageDir "AppxManifest.xml") /of $PriOut /o
if ($LASTEXITCODE -ne 0) { throw "makepri new failed" }

if (-not $OutFile) {
    $OutFile = Join-Path $BundleMsixDir "AlgoLang-Studio_${Version4}_x64.msix"
}
& $MakeAppx pack /o /d $StageDir /p $OutFile
if ($LASTEXITCODE -ne 0) { throw "makeappx pack failed" }

Write-Host ""
Write-Host "Built Microsoft Store MSIX package:" -ForegroundColor Green
Get-Item $OutFile | Select-Object FullName, Length
