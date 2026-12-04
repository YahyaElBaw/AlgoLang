# Installs Algo (`algo.exe`, `algoc.exe`, `libalgort.a`), adds it to User PATH,
# registers `.algo` files & icon in Windows Explorer, and installs the IDE extension globally.
param(
    [string]$Prefix = "$env:LOCALAPPDATA\Programs\Algo",
    [switch]$SkipFileAssoc,
    [switch]$SkipIde,
    [switch]$MinimalIconTheme
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$BuildDir = Join-Path $Root "build"

$env:PATH = "C:\msys64\ucrt64\bin;C:\msys64\usr\bin;" + $env:PATH

if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    throw "CMake not found. In an MSYS2 UCRT64 shell run: pacman -S mingw-w64-ucrt-x86_64-llvm mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja diffutils grep"
}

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

Write-Host "Installed Algo to $Prefix and updated User PATH."

if (-not $SkipFileAssoc) {
    $IdeExe = "D:\Antigravity IDE\Antigravity IDE.exe"
    if (-not (Test-Path $IdeExe)) {
        $IdeExe = "$env:LOCALAPPDATA\Programs\Microsoft VS Code\Code.exe"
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
        Set-ItemProperty -Path "HKCU:\Software\Classes\Algo.SourceFile\shell\open" -Name "(Default)" -Value "Open in IDE"
        New-Item -Path "HKCU:\Software\Classes\Algo.SourceFile\shell\open\command" -Force | Out-Null
        Set-ItemProperty -Path "HKCU:\Software\Classes\Algo.SourceFile\shell\open\command" -Name "(Default)" -Value "`"$IdeExe`" `"%1`""
    }

    New-Item -Path "HKCU:\Software\Classes\Algo.SourceFile\shell\run" -Force | Out-Null
    Set-ItemProperty -Path "HKCU:\Software\Classes\Algo.SourceFile\shell\run" -Name "(Default)" -Value "Run with Algo"
    Set-ItemProperty -Path "HKCU:\Software\Classes\Algo.SourceFile\shell\run" -Name "Icon" -Value "`"$AlgoExe`",0"
    New-Item -Path "HKCU:\Software\Classes\Algo.SourceFile\shell\run\command" -Force | Out-Null
    Set-ItemProperty -Path "HKCU:\Software\Classes\Algo.SourceFile\shell\run\command" -Name "(Default)" -Value "cmd.exe /k `"chcp 65001 >nul && `"$AlgoExe`" run `"%1`"`""

    # Refresh Windows Explorer file icon cache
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
