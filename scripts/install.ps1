# Installs Algo (`algo.exe`, `algoc.exe`, `libalgort.a`), optionally installs AlgoLang Studio,
# configures your default `.algo` projects root folder, updates User PATH, registers `.algo` files,
# and installs the VS Code / Antigravity IDE extension globally.
param(
    [string]$Prefix = "$env:LOCALAPPDATA\Programs\Algo",
    [string]$ProjectsDir = "",
    [switch]$WithStudio,
    [switch]$NonInteractive,
    [switch]$SkipFileAssoc,
    [switch]$SkipIde,
    [switch]$MinimalIconTheme
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$BuildDir = Join-Path $Root "build"

$env:PATH = "C:\msys64\ucrt64\bin;C:\msys64\usr\bin;C:\Rust\bin;" + $env:PATH

if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    throw "CMake not found. In an MSYS2 UCRT64 shell run: pacman -S mingw-w64-ucrt-x86_64-llvm mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja diffutils grep"
}

# 1. Pick or resolve default `.algo` projects root directory for AlgoLang Studio Save-As (F5)
$DefaultProjects = Join-Path ([Environment]::GetFolderPath("MyDocuments")) "AlgoLang"
if (-not $ProjectsDir) {
    if ($NonInteractive) {
        $ProjectsDir = $DefaultProjects
    } else {
        $entered = Read-Host "Default folder for your .algo files [press Enter for $DefaultProjects]"
        $ProjectsDir = if ([string]::IsNullOrWhiteSpace($entered)) { $DefaultProjects } else { $entered.Trim() }
    }
}
New-Item -ItemType Directory -Force -Path $ProjectsDir | Out-Null

# Persist Studio settings so Save-As (F5) defaults to the chosen projects folder
$StudioConfigDir = Join-Path $env:APPDATA "org.algolang.studio"
$StudioSettingsPath = Join-Path $StudioConfigDir "settings.json"
New-Item -ItemType Directory -Force -Path $StudioConfigDir | Out-Null
$SettingsObj = if (Test-Path $StudioSettingsPath) {
    try { Get-Content -Raw -Encoding UTF8 $StudioSettingsPath | ConvertFrom-Json } catch { $null }
} else { $null }
if (-not $SettingsObj) {
    $SettingsObj = [PSCustomObject]@{
        defaultProjectsDir = $ProjectsDir
        theme = "system"
        fontSize = 14
        autoSave = $false
        autoReplaceArrows = $true
        optLevel = "O2"
        setupCompleted = $true
    }
} else {
    if (-not $SettingsObj.defaultProjectsDir -or $PSBoundParameters.ContainsKey('ProjectsDir')) {
        $SettingsObj | Add-Member -NotePropertyName "defaultProjectsDir" -NotePropertyValue $ProjectsDir -Force
    }
    $SettingsObj | Add-Member -NotePropertyName "setupCompleted" -NotePropertyValue $true -Force
}
$Utf8NoBom = New-Object System.Text.UTF8Encoding($false)
[System.IO.File]::WriteAllText($StudioSettingsPath, ($SettingsObj | ConvertTo-Json -Depth 8), $Utf8NoBom)
Write-Host "Configured default .algo projects folder: $ProjectsDir"

# 2. Build and install compiler (`algo.exe`, `algoc.exe`, `libalgort.a`, `algo.ico`)
if (-not (Test-Path (Join-Path $BuildDir "build.ninja"))) {
    cmake -S $Root -B $BuildDir -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ -DLLVM_DIR=C:/msys64/ucrt64/lib/cmake/llvm
}
cmake --build $BuildDir -j
cmake --install $BuildDir --prefix $Prefix

$BinDir = Join-Path $Prefix "bin"
$AlgoExe = Join-Path $BinDir "algo.exe"
$IconFile = Join-Path $Prefix "share\icons\algo.ico"

# Update User PATH: prefer installed bin dir over repo build dir, ensure MSYS2 UCRT64 bin is present
$userPath = [Environment]::GetEnvironmentVariable("Path", "User")
$parts = @($userPath -split ';' | Where-Object { $_ -and $_.Trim() -ne '' -and $_ -ne $BuildDir })
foreach ($p in @($BinDir, "C:\msys64\ucrt64\bin")) {
    if ((Test-Path $p) -and ($parts -notcontains $p)) {
        $parts += $p
    }
}
[Environment]::SetEnvironmentVariable("Path", ($parts -join ';'), "User")

# Notify Windows Explorer / running shell launchers that User PATH changed
Add-Type -Namespace Win32 -Name NativeMethods -MemberDefinition @'
[DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Auto)]
public static extern IntPtr SendMessageTimeout(
    IntPtr hWnd, uint Msg, UIntPtr wParam, string lParam,
    uint fuFlags, uint uTimeout, out UIntPtr lpdwResult);
[DllImport("shell32.dll")]
public static extern void SHChangeNotify(int wEventId, int uFlags, IntPtr dwItem1, IntPtr dwItem2);
'@
$result = [UIntPtr]::Zero
[Win32.NativeMethods]::SendMessageTimeout([IntPtr]0xffff, 0x001A, [UIntPtr]::Zero, "Environment", 2, 5000, [ref]$result) | Out-Null

Write-Host "Installed Algo CLI to $Prefix and updated User PATH."

# 3. Install AlgoLang Studio (Tauri desktop app) when built or requested via -WithStudio
$StudioReleaseDir = Join-Path $Root "ide\src-tauri\target\release"
$StudioReleaseExe = Join-Path $StudioReleaseDir "algolang-studio.exe"
$InstalledStudioExe = $null

if ($WithStudio -and -not (Test-Path $StudioReleaseExe)) {
    $IdeDir = Join-Path $Root "ide"
    if (-not (Get-Command cargo -ErrorAction SilentlyContinue) -or -not (Get-Command npm -ErrorAction SilentlyContinue)) {
        throw "Building AlgoLang Studio requires Node.js (npm) and Rust (cargo)."
    }
    if (-not (Test-Path (Join-Path $IdeDir "node_modules"))) {
        npm --prefix $IdeDir install
    }
    npm --prefix $IdeDir run prepare-sidecar
    if ($env:CURL_CA_BUNDLE -and (Test-Path $env:CURL_CA_BUNDLE)) {
        $env:CARGO_HTTP_CAINFO = $env:CURL_CA_BUNDLE
        $env:CARGO_HTTP_CHECK_REVOKE = "false"
    }
    npm --prefix $IdeDir run tauri -- build --no-bundle
}

if ($WithStudio -or (Test-Path $StudioReleaseExe)) {
    if (Test-Path $StudioReleaseExe) {
        $StudioInstallDir = Join-Path $Prefix "studio"
        $StudioBinDir = Join-Path $StudioInstallDir "binaries"
        New-Item -ItemType Directory -Force -Path $StudioInstallDir,$StudioBinDir | Out-Null
        Copy-Item -Force $StudioReleaseExe (Join-Path $StudioInstallDir "algolang-studio.exe")
        Get-ChildItem -Path $StudioReleaseDir -Filter "*.dll" -ErrorAction SilentlyContinue | ForEach-Object {
            Copy-Item -Force $_.FullName (Join-Path $StudioInstallDir $_.Name)
        }
        Copy-Item -Force (Join-Path $BinDir "algo.exe") (Join-Path $StudioInstallDir "algo.exe")
        Copy-Item -Force (Join-Path $BinDir "algoc.exe") (Join-Path $StudioInstallDir "algoc.exe")
        $LibRt = Join-Path $Prefix "lib\libalgort.a"
        if (Test-Path $LibRt) {
            Copy-Item -Force $LibRt (Join-Path $StudioBinDir "libalgort.a")
        }
        $InstalledStudioExe = Join-Path $StudioInstallDir "algolang-studio.exe"

        # Create Start Menu shortcut
        try {
            $StartMenuDir = Join-Path ([Environment]::GetFolderPath("Programs")) "AlgoLang Studio"
            New-Item -ItemType Directory -Force -Path $StartMenuDir | Out-Null
            $Wsh = New-Object -ComObject WScript.Shell
            $Shortcut = $Wsh.CreateShortcut((Join-Path $StartMenuDir "AlgoLang Studio.lnk"))
            $Shortcut.TargetPath = $InstalledStudioExe
            $Shortcut.WorkingDirectory = $ProjectsDir
            if (Test-Path $IconFile) { $Shortcut.IconLocation = "$IconFile,0" }
            $Shortcut.Save()
        } catch {
            Write-Warning "Could not create Start Menu shortcut: $_"
        }

        Write-Host "Installed AlgoLang Studio to $InstalledStudioExe"
    }
}

# 4. Windows Explorer `.algo` file association & custom `AL` icon
if (-not $SkipFileAssoc) {
    $IdeExe = if ($InstalledStudioExe -and (Test-Path $InstalledStudioExe)) {
        $InstalledStudioExe
    } else {
        $cand = "D:\Antigravity IDE\Antigravity IDE.exe"
        if (-not (Test-Path $cand)) { "$env:LOCALAPPDATA\Programs\Microsoft VS Code\Code.exe" } else { $cand }
    }

    New-Item -Path "HKCU:\Software\Classes\.algo" -Force | Out-Null
    Set-ItemProperty -Path "HKCU:\Software\Classes\.algo" -Name "(Default)" -Value "Algo.SourceFile"
    Set-ItemProperty -Path "HKCU:\Software\Classes\.algo" -Name "Content Type" -Value "text/plain"
    Set-ItemProperty -Path "HKCU:\Software\Classes\.algo" -Name "PerceivedType" -Value "text"

    New-Item -Path "HKCU:\Software\Classes\Algo.SourceFile" -Force | Out-Null
    Set-ItemProperty -Path "HKCU:\Software\Classes\Algo.SourceFile" -Name "(Default)" -Value "Algo Source File"

    if (Test-Path $IconFile) {
        New-Item -Path "HKCU:\Software\Classes\Algo.SourceFile\DefaultIcon" -Force | Out-Null
        Set-ItemProperty -Path "HKCU:\Software\Classes\Algo.SourceFile\DefaultIcon" -Name "(Default)" -Value "`"$IconFile`",0"
    } elseif (Test-Path $IdeExe) {
        New-Item -Path "HKCU:\Software\Classes\Algo.SourceFile\DefaultIcon" -Force | Out-Null
        Set-ItemProperty -Path "HKCU:\Software\Classes\Algo.SourceFile\DefaultIcon" -Name "(Default)" -Value "`"$IdeExe`",0"
    }

    if (Test-Path $IdeExe) {
        New-Item -Path "HKCU:\Software\Classes\Algo.SourceFile\shell\open" -Force | Out-Null
        $OpenLabel = if ($InstalledStudioExe -and ($IdeExe -eq $InstalledStudioExe)) { "Open in AlgoLang Studio" } else { "Open in IDE" }
        Set-ItemProperty -Path "HKCU:\Software\Classes\Algo.SourceFile\shell\open" -Name "(Default)" -Value $OpenLabel
        New-Item -Path "HKCU:\Software\Classes\Algo.SourceFile\shell\open\command" -Force | Out-Null
        Set-ItemProperty -Path "HKCU:\Software\Classes\Algo.SourceFile\shell\open\command" -Name "(Default)" -Value "`"$IdeExe`" `"%1`""
    }

    New-Item -Path "HKCU:\Software\Classes\Algo.SourceFile\shell\run" -Force | Out-Null
    Set-ItemProperty -Path "HKCU:\Software\Classes\Algo.SourceFile\shell\run" -Name "(Default)" -Value "Run with Algo"
    Set-ItemProperty -Path "HKCU:\Software\Classes\Algo.SourceFile\shell\run" -Name "Icon" -Value "`"$AlgoExe`",0"
    New-Item -Path "HKCU:\Software\Classes\Algo.SourceFile\shell\run\command" -Force | Out-Null
    Set-ItemProperty -Path "HKCU:\Software\Classes\Algo.SourceFile\shell\run\command" -Name "(Default)" -Value "cmd.exe /k `"chcp 65001 >nul && `"$AlgoExe`" run `"%1`"`""

    [Win32.NativeMethods]::SHChangeNotify(0x08000000, 0x0000, [IntPtr]::Zero, [IntPtr]::Zero)
    if (Get-Command ie4uinit.exe -ErrorAction SilentlyContinue) {
        ie4uinit.exe -show | Out-Null
    }

    Write-Host "Registered .algo file association and icon under HKCU:\Software\Classes\.algo"
}

if (-not $SkipIde) {
    $IdeScript = Join-Path $PSScriptRoot "install-ide.ps1"
    if (Test-Path $IdeScript) {
        & $IdeScript -MinimalIconTheme:$MinimalIconTheme
    }
}
