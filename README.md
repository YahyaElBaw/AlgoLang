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
- `scripts/` — Install helpers (`install.ps1` for Windows, `install.sh` for Linux/macOS)
- `editor/vscode-algo/` — VS Code / Antigravity IDE extension (custom `.algo` icon, syntax highlighting, snippets, top-right Run button, CodeLens, `Ctrl+Shift+R`)
- `.vscode/tasks.json` — Workspace tasks for Run, Build, and Test
- `examples/` — Sample `.algo` programs (`factorielle.algo`, `max.algo`)

## Building & Installing

### Windows (MSYS2 UCRT64)
1. Install MSYS2 packages:
   ```sh
   pacman -S mingw-w64-ucrt-x86_64-llvm mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja diffutils grep
   ```
2. Build, install to `%LOCALAPPDATA%\Programs\Algo`, add to User `PATH`, and register `.algo` file association & icon:
   ```powershell
   powershell -ExecutionPolicy Bypass -File scripts\install.ps1
   ```

### Linux (Ubuntu / Debian)
```sh
sudo apt install build-essential cmake llvm-18-dev
sudo ./scripts/install.sh
```

### macOS (Homebrew)
```sh
brew install llvm cmake
cmake -S . -B build -DLLVM_DIR=$(brew --prefix llvm)/lib/cmake/llvm
cmake --build build -j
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

Open any `.algo` file to get:
- Custom `.algo` language icon
- Top-right **`▶` Run** button (`Ctrl+Shift+R`)
- **`▶ Run` / `⚙ Build`** CodeLens above `Algorithme` / `Début`
- Bottom-right **`▶ Algo Run`** status bar button

Package or install from `editor/vscode-algo/`:
```sh
cd editor/vscode-algo
vsce package
```
