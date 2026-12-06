<#
.SYNOPSIS
    One-command AlgoLang + AlgoLang Studio installer for Windows.
    Can be downloaded from the docs site or executed directly via:
      irm https://yahyaelbaw.github.io/AlgoLang/install-studio.ps1 | iex
#>
param(
    [string]$InstallRepoDir = "$env:LOCALAPPDATA\AlgoLang",
    [string]$Prefix = "$env:LOCALAPPDATA\Programs\Algo",
    [string]$ProjectsDir = "",
    [switch]$NonInteractive
)

$ErrorActionPreference = "Stop"

Write-Host ""
Write-Host "=== AlgoLang Studio Installer ===" -ForegroundColor Cyan

# Ensure Git is installed if we are running outside an existing checkout
$RepoRoot = $null
if ($PSScriptRoot -and (Test-Path (Join-Path (Split-Path -Parent $PSScriptRoot) "scripts\install.ps1"))) {
    $RepoRoot = Split-Path -Parent $PSScriptRoot
} elseif ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot "..\scripts\install.ps1"))) {
    $RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
} else {
    if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
        throw "Git is required to clone AlgoLang. Install Git for Windows (https://git-scm.com/) and try again."
    }
    if (Test-Path (Join-Path $InstallRepoDir ".git")) {
        Write-Host "Updating existing AlgoLang checkout at $InstallRepoDir..."
        git -C $InstallRepoDir pull --ff-only
    } else {
        Write-Host "Cloning AlgoLang into $InstallRepoDir..."
        git clone https://github.com/YahyaElBaw/AlgoLang.git $InstallRepoDir
    }
    $RepoRoot = $InstallRepoDir
}

$InstallerScript = Join-Path $RepoRoot "scripts\install.ps1"
if (-not (Test-Path $InstallerScript)) {
    throw "Could not find $InstallerScript"
}

$InvokeArgs = @{
    WithStudio = $true
    Prefix     = $Prefix
}
if ($ProjectsDir) { $InvokeArgs.ProjectsDir = $ProjectsDir }
if ($NonInteractive) { $InvokeArgs.NonInteractive = $true }

& $InstallerScript @InvokeArgs
