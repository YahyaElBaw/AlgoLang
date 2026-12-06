<p align="center">
  <img src="icons/algo.png" alt="AlgoLang Logo" width="120" />
</p>

# Algo (`algo` / `algoc`)

Compiler and runner for the French *algorithmique* language (`Algorithme ... Début ... Fin`) built in C++17 on LLVM (18+).

📖 **Documentation:** https://yahyaelbaw.github.io/AlgoLang/

## Project layout

- `CMakeLists.txt` — CMake build & install configuration (supports LLVM 18+ on Linux, macOS, and Windows/MSYS2)
- `src/` — Compiler front end, driver (`algoc`), and standalone CLI launcher (`algo`)
- `runtime/` — C runtime (`libalgort.a`) for `Lire`, `Écrire`, strings, and runtime errors
- `icons/` — Official AlgoLang SVG, PNG, and Windows `.ico` icons
- `docs/` — Documentation website ([`docs/index.html`](docs/index.html))
- `scripts/` — Install helpers (`install.ps1` / `install-ide.ps1` for Windows, `install.sh` / `install-ide.sh` for Linux/macOS)
- `editor/vscode-algo/` — VS Code / Antigravity IDE extension (custom `.algo` icon, syntax highlighting, snippets, top-right Run button, CodeLens, `Ctrl+Shift+R`)
- `.vscode/tasks.json` — Workspace tasks for Run, Build, and Test
- `examples/` — Sample `.algo` programs (`factorielle.algo`, `max.algo`)

## Building & Installing Globally

### Windows (MSYS2 UCRT64)
1. Install MSYS2 packages once in an **MSYS2 UCRT64** shell:
   ```sh
   pacman -S mingw-w64-ucrt-x86_64-llvm mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja diffutils grep
   ```
2. Run this single **PowerShell** command from anywhere to clone AlgoLang and install **everything globally** (`algo`/`algoc` on User `PATH`, default `.algo` projects folder, `.algo` Windows Explorer association & `algo.ico` file icon, and the IDE extension in VS Code / Antigravity IDE / Cursor):
   ```powershell
   git clone https://github.com/YahyaElBaw/AlgoLang.git "$env:LOCALAPPDATA\AlgoLang" ; powershell -ExecutionPolicy Bypass -File "$env:LOCALAPPDATA\AlgoLang\scripts\install.ps1"
   ```
   *(From an existing clone: `powershell -ExecutionPolicy Bypass -File scripts\install.ps1`. Add `-WithStudio` to also build & install **AlgoLang Studio** (`ide/`) with a Start Menu shortcut, `-ProjectsDir "D:\MesAlgos"` to pre-set your `.algo` root folder, or `-MinimalIconTheme` for the custom `AL` SVG inside VS Code/Antigravity.)*

### Linux (Ubuntu / Debian)
```sh
sudo apt install build-essential cmake llvm-18-dev
git clone https://github.com/YahyaElBaw/AlgoLang.git && cd AlgoLang && sudo ./scripts/install.sh
```

### macOS (Homebrew)
```sh
brew install llvm cmake
git clone https://github.com/YahyaElBaw/AlgoLang.git && cd AlgoLang && sudo ./scripts/install.sh
```

## Usage

### Instant run (`algo run` / `algoc --run`)
Runs an `.algo` file directly in-process via LLVM ORC `LLJIT`:
```sh
algo run examples/factorielle.algo
# or shorthand:
algo examples/factorielle.algo
# or directly with algoc:
algoc --run examples/factorielle.algo
```

### Build native executables & IR (`algo build` / `algoc`)
```sh
algo build examples/factorielle.algo -o fact
algo ir examples/max.algo
algoc examples/factorielle.algo -o fact
```

Options for `algoc`:
- `-o <output>` — Output executable, `.o`, or `.ll` (or `-` for stdout with `--emit-llvm`)
- `-O0`, `-O1`, `-O2` (default), `-O3` — LLVM optimization level
- `-c` — Emit object file only
- `--emit-llvm` — Emit textual LLVM IR
- `--run` / `-r` — Execute immediately via LLVM ORC `LLJIT`

## Editor Extension (VS Code & Antigravity IDE)

Open any `.algo` file anywhere on your PC to get:
- Custom `.algo` language icon
- Top-right **`▶` Run** button (`Ctrl+Shift+R`)
- **`▶ Run` / `⚙ Build`** CodeLens above `Algorithme` / `Début`
- Bottom-right **`▶ Algo Run`** status bar button

Install globally into VS Code, Antigravity IDE, Cursor, or VSCodium from the repository root (no `vsce` or Node.js required):
```powershell
# Windows (PowerShell) — add -MinimalIconTheme to display the AL SVG in IDE Explorer/tabs:
powershell -ExecutionPolicy Bypass -File scripts\install-ide.ps1
```
```sh
# Linux / macOS:
./scripts/install-ide.sh
```

Or package & install manually from `editor/vscode-algo/`:
```sh
cd editor/vscode-algo
vsce package
code --install-extension algolang-1.1.10.vsix
```
