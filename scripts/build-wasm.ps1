# Builds the AlgoLang WebAssembly simulator (docs/wasm/algo_sim.js + docs/wasm/algo_sim.wasm)
# reusing the C++17 front end (Diag, AST, Lexer, Parser, Sema, Frontend) and AST interpreter.
param(
    [string]$EmsdkDir = "$env:LOCALAPPDATA\emsdk"
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$OutDir = Join-Path $Root "docs\wasm"
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

$emppCmd = Get-Command em++ -ErrorAction SilentlyContinue
if (-not $emppCmd) {
    $envBat = Join-Path $EmsdkDir "emsdk_env.bat"
    $emBin = Join-Path $EmsdkDir "upstream\emscripten"
    $cand = @("em++.exe", "em++.bat") | ForEach-Object { Join-Path $emBin $_ } | Where-Object { Test-Path $_ } | Select-Object -First 1
    if (-not $cand) {
        throw "Emscripten SDK not found in $EmsdkDir and em++ is not in PATH."
    }
    if (Test-Path $envBat) {
        $envLines = cmd /c "`"$envBat`" > nul 2>&1 && set"
        foreach ($line in $envLines) {
            if ($line -match '^([^=]+)=(.*)$') {
                [Environment]::SetEnvironmentVariable($matches[1], $matches[2], "Process")
            }
        }
    }
    $env:PATH = "$emBin;$EmsdkDir;$env:PATH"
    $emppCmd = Get-Command $cand
}
$emppExe = if ($emppCmd.Source) { $emppCmd.Source } else { $emppCmd.Path }

$Sources = @(
    "src\Diag.cpp",
    "src\AST.cpp",
    "src\Lexer.cpp",
    "src\Parser.cpp",
    "src\Sema.cpp",
    "src\Frontend.cpp",
    "src\sim\Interpreter.cpp",
    "src\wasm\sim_wasm.cpp"
) | ForEach-Object { Join-Path $Root $_ }

$OutJs = Join-Path $OutDir "algo_sim.js"

$ArgsList = @(
    "-std=c++17",
    "-O2",
    "-fexceptions",
    "-I", (Join-Path $Root "src")
) + $Sources + @(
    "-sMODULARIZE=1",
    "-sEXPORT_NAME=createAlgoSim",
    "-sENVIRONMENT=web,worker,node",
    "-sALLOW_MEMORY_GROWTH=1",
    "-sDISABLE_EXCEPTION_CATCHING=0",
    "-sEXPORTED_FUNCTIONS=['_algo_web_run','_algo_web_check']",
    "-sEXPORTED_RUNTIME_METHODS=['ccall','cwrap','UTF8ToString','stringToUTF8']",
    "-o", $OutJs
)

Write-Host "Building WebAssembly simulator -> $OutJs"
& $emppExe @ArgsList
if ($LASTEXITCODE -ne 0) {
    throw "em++ failed with exit code $LASTEXITCODE"
}
Write-Host "Built docs/wasm/algo_sim.js and docs/wasm/algo_sim.wasm"
