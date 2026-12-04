# Packages and installs the Algo IDE extension globally for VS Code, Antigravity IDE, Cursor, and VSCodium.
# Does not require Node.js or `vsce` (uses `vsce` if available, otherwise packages the VSIX directly).
param(
    [string]$KeepVsixPath = "",
    [switch]$MinimalIconTheme
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$ExtDir = Join-Path $Root "editor\vscode-algo"
$PkgPath = Join-Path $ExtDir "package.json"

if (-not (Test-Path $PkgPath)) {
    throw "Extension manifest not found at $PkgPath"
}

$Pkg = Get-Content -Raw -Encoding UTF8 $PkgPath | ConvertFrom-Json
$ExtName = "$($Pkg.name)-$($Pkg.version).vsix"
$TempVsix = if ($KeepVsixPath) { $KeepVsixPath } else { Join-Path ([System.IO.Path]::GetTempPath()) $ExtName }

if (Test-Path $TempVsix) {
    Remove-Item -Force $TempVsix
}

$VsceCmd = Get-Command vsce -ErrorAction SilentlyContinue
if ($VsceCmd) {
    Write-Host "Packaging $ExtName with vsce..."
    Push-Location $ExtDir
    try {
        & $VsceCmd.Source package --out $TempVsix | Out-Null
    } finally {
        Pop-Location
    }
} else {
    Write-Host "Packaging $ExtName (zero-dependency VSIX builder)..."
    Add-Type -AssemblyName System.IO.Compression
    Add-Type -AssemblyName System.IO.Compression.FileSystem

    $EscapeXml = {
        param([string]$Value)
        if ($null -eq $Value) { return "" }
        return [System.Security.SecurityElement]::Escape($Value)
    }

    $ContentTypes = @'
<?xml version="1.0" encoding="utf-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension=".js" ContentType="application/javascript"/><Default Extension=".json" ContentType="application/json"/><Default Extension=".md" ContentType="text/markdown"/><Default Extension=".png" ContentType="image/png"/><Default Extension=".svg" ContentType="image/svg+xml"/><Default Extension=".txt" ContentType="text/plain"/><Default Extension=".vsixmanifest" ContentType="text/xml"/></Types>
'@

    $Tags = "algo,Algo,AlgoLang,algorithmique,__ext_algo"
    $RepoUrl = if ($Pkg.repository -and $Pkg.repository.url) { & $EscapeXml $Pkg.repository.url } else { "https://github.com/YahyaElBaw/AlgoLang.git" }
    $HomepageUrl = if ($Pkg.homepage) { & $EscapeXml $Pkg.homepage } else { "https://github.com/YahyaElBaw/AlgoLang" }
    $IssuesUrl = ($HomepageUrl.TrimEnd('/')) + "/issues"

    $Manifest = @"
<?xml version="1.0" encoding="utf-8"?>
<PackageManifest Version="2.0.0" xmlns="http://schemas.microsoft.com/developer/vsx-schema/2011" xmlns:d="http://schemas.microsoft.com/developer/vsx-schema-design/2011">
  <Metadata>
    <Identity Language="en-US" Id="$(& $EscapeXml $Pkg.name)" Version="$(& $EscapeXml $Pkg.version)" Publisher="$(& $EscapeXml $Pkg.publisher)" />
    <DisplayName>$(& $EscapeXml $Pkg.displayName)</DisplayName>
    <Description xml:space="preserve">$(& $EscapeXml $Pkg.description)</Description>
    <Tags>$Tags</Tags>
    <Categories>Programming Languages,Snippets</Categories>
    <GalleryFlags>Public</GalleryFlags>
    <Properties>
      <Property Id="Microsoft.VisualStudio.Code.Engine" Value="$(& $EscapeXml $Pkg.engines.vscode)" />
      <Property Id="Microsoft.VisualStudio.Code.ExtensionDependencies" Value="" />
      <Property Id="Microsoft.VisualStudio.Code.ExtensionPack" Value="" />
      <Property Id="Microsoft.VisualStudio.Code.ExtensionKind" Value="workspace" />
      <Property Id="Microsoft.VisualStudio.Code.LocalizedLanguages" Value="" />
      <Property Id="Microsoft.VisualStudio.Code.EnabledApiProposals" Value="" />
      <Property Id="Microsoft.VisualStudio.Code.ExecutesCode" Value="true" />
      <Property Id="Microsoft.VisualStudio.Services.Links.Source" Value="$RepoUrl" />
      <Property Id="Microsoft.VisualStudio.Services.Links.Getstarted" Value="$RepoUrl" />
      <Property Id="Microsoft.VisualStudio.Services.Links.GitHub" Value="$RepoUrl" />
      <Property Id="Microsoft.VisualStudio.Services.Links.Support" Value="$IssuesUrl" />
      <Property Id="Microsoft.VisualStudio.Services.Links.Learn" Value="$HomepageUrl" />
      <Property Id="Microsoft.VisualStudio.Services.GitHubFlavoredMarkdown" Value="true" />
      <Property Id="Microsoft.VisualStudio.Services.Content.Pricing" Value="Free" />
    </Properties>
    <License>extension/LICENSE.txt</License>
    <Icon>extension/icon.png</Icon>
  </Metadata>
  <Installation>
    <InstallationTarget Id="Microsoft.VisualStudio.Code" />
  </Installation>
  <Dependencies />
  <Assets>
    <Asset Type="Microsoft.VisualStudio.Code.Manifest" Path="extension/package.json" Addressable="true" />
    <Asset Type="Microsoft.VisualStudio.Services.Content.Details" Path="extension/readme.md" Addressable="true" />
    <Asset Type="Microsoft.VisualStudio.Services.Content.License" Path="extension/LICENSE.txt" Addressable="true" />
    <Asset Type="Microsoft.VisualStudio.Services.Icons.Default" Path="extension/icon.png" Addressable="true" />
  </Assets>
</PackageManifest>
"@

    $Archive = [System.IO.Compression.ZipFile]::Open($TempVsix, [System.IO.Compression.ZipArchiveMode]::Create)
    try {
        $AddTextEntry = {
            param([string]$EntryName, [string]$Text)
            $Entry = $Archive.CreateEntry($EntryName, [System.IO.Compression.CompressionLevel]::Optimal)
            $Stream = $Entry.Open()
            try {
                $Writer = New-Object System.IO.StreamWriter($Stream, (New-Object System.Text.UTF8Encoding($false)))
                $Writer.Write($Text)
                $Writer.Flush()
            } finally {
                $Stream.Dispose()
            }
        }

        & $AddTextEntry "[Content_Types].xml" $ContentTypes
        & $AddTextEntry "extension.vsixmanifest" $Manifest

        $ExtPrefix = $ExtDir.TrimEnd('\', '/') + '\'
        Get-ChildItem -Path $ExtDir -Recurse -File | Where-Object {
            $_.Name -ne ".vscodeignore" -and $_.Extension -ne ".vsix"
        } | ForEach-Object {
            $Rel = $_.FullName.Substring($ExtPrefix.Length).Replace('\', '/')
            if ($Rel -ceq "README.md") { $Rel = "readme.md" }
            if ($Rel -ceq "LICENSE") { $Rel = "LICENSE.txt" }
            [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                $Archive,
                $_.FullName,
                "extension/$Rel",
                [System.IO.Compression.CompressionLevel]::Optimal
            ) | Out-Null
        }
    } finally {
        $Archive.Dispose()
    }
}

$CandidateClis = @(
    @{ Label = "VS Code"; Names = @("code", "code.cmd"); Paths = @(
        "$env:LOCALAPPDATA\Programs\Microsoft VS Code\bin\code.cmd",
        "$env:ProgramFiles\Microsoft VS Code\bin\code.cmd"
    )},
    @{ Label = "Antigravity IDE"; Names = @("antigravity-ide", "antigravity-ide.cmd"); Paths = @(
        "D:\Antigravity IDE\bin\antigravity-ide.cmd",
        "$env:LOCALAPPDATA\Programs\Antigravity IDE\bin\antigravity-ide.cmd",
        "$env:ProgramFiles\Antigravity IDE\bin\antigravity-ide.cmd"
    )},
    @{ Label = "Antigravity"; Names = @("antigravity", "antigravity.cmd"); Paths = @(
        "$env:LOCALAPPDATA\Programs\Antigravity\bin\antigravity.cmd",
        "$env:ProgramFiles\Antigravity\bin\antigravity.cmd"
    )},
    @{ Label = "Cursor"; Names = @("cursor", "cursor.cmd"); Paths = @(
        "$env:LOCALAPPDATA\Programs\cursor\resources\app\bin\cursor.cmd"
    )},
    @{ Label = "VSCodium"; Names = @("codium", "codium.cmd"); Paths = @(
        "$env:LOCALAPPDATA\Programs\VSCodium\bin\codium.cmd",
        "$env:ProgramFiles\VSCodium\bin\codium.cmd"
    )}
)

$InstalledCount = 0
$SeenTargets = @{}

foreach ($Ide in $CandidateClis) {
    $Resolved = $null
    foreach ($n in $Ide.Names) {
        $cmd = Get-Command $n -ErrorAction SilentlyContinue
        if ($cmd) {
            $Resolved = $cmd.Source
            break
        }
    }
    if (-not $Resolved) {
        foreach ($p in $Ide.Paths) {
            if (Test-Path $p) {
                $Resolved = $p
                break
            }
        }
    }
    if ($Resolved -and -not $SeenTargets.ContainsKey($Resolved.ToLowerInvariant())) {
        $SeenTargets[$Resolved.ToLowerInvariant()] = $true
        Write-Host "Installing Algo extension into $($Ide.Label) ($Resolved)..."
        & $Resolved --install-extension $TempVsix --force
        if ($LASTEXITCODE -eq 0) {
            $InstalledCount++
        }
    }
}

if (-not $KeepVsixPath -and (Test-Path $TempVsix)) {
    Remove-Item -Force $TempVsix
}

if ($MinimalIconTheme) {
    $SettingsFiles = @(
        "$env:APPDATA\Code\User\settings.json",
        "$env:APPDATA\Antigravity IDE\User\settings.json",
        "$env:APPDATA\Antigravity\User\settings.json",
        "$env:APPDATA\Cursor\User\settings.json"
    )
    foreach ($sf in $SettingsFiles) {
        $dir = Split-Path -Parent $sf
        if (Test-Path $dir) {
            $jsonObj = if (Test-Path $sf) { Get-Content -Raw -Encoding UTF8 $sf | ConvertFrom-Json } else { [PSCustomObject]@{} }
            $jsonObj | Add-Member -NotePropertyName "workbench.iconTheme" -NotePropertyValue "minimal" -Force
            $jsonObj | ConvertTo-Json -Depth 16 | Set-Content -Encoding UTF8 $sf
            Write-Host "Set workbench.iconTheme = 'minimal' in $sf"
        }
    }
}

if ($InstalledCount -gt 0) {
    Write-Host "Algo IDE extension installed globally in $InstalledCount editor(s)."
    Write-Host "Tip: To show the custom AL SVG icon in IDE tabs/Explorer, select File Icon Theme -> Minimal (Ctrl+K Ctrl+T) or run with -MinimalIconTheme."
} else {
    Write-Warning "No supported editor CLI (code, antigravity-ide, antigravity, cursor, codium) was found. Package saved? Use: vsce package && code --install-extension $ExtName"
}
