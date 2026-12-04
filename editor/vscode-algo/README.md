# Algo (LLVM) for VS Code & Antigravity IDE

Language support, syntax highlighting, snippets, and one-click execution for **Algo** (`.algo`), the French *algorithmique* language compiled with LLVM.

## Features
- **One-click Run (`▶` button / `Ctrl+Shift+R`)** — auto-saves and runs the active `.algo` file via `algo run` (LLVM ORC `LLJIT`)
- **Build Native Executable (`Ctrl+Shift+B`)** and **Show LLVM IR**
- **CodeLens** (`▶ Run` / `⚙ Build`) above `Algorithme` / `Début`
- **Syntax highlighting & snippets** for all French algorithmique keywords (`Algorithme`, `Const`, `Var`, `Début`, `Fin`, `Si/Alors/SinonSi/Sinon/FinSi`, `TantQue`, `Pour`, `Répéter/Jusqu'à`, `Fonction`, `Procédure`, `Écrire`, `Lire`, `long`)
- **Custom language icon** for `.algo` files

## Requirements
Install the `algo` compiler from [AlgoLang](https://github.com/YahyaElBaw/AlgoLang) and ensure `algo` is on your `PATH` (or configure `algo.executablePath` in Settings).
