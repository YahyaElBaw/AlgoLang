const vscode = require('vscode');
const fs = require('fs');
const path = require('path');

function findAlgoExe(filePath) {
    const cfg = vscode.workspace.getConfiguration('algo').get('executablePath');
    if (cfg && cfg.trim()) return cfg.trim();

    const exeName = process.platform === 'win32' ? 'algo.exe' : 'algo';

    // 1. Check workspace folders
    const folders = vscode.workspace.workspaceFolders || [];
    for (const f of folders) {
        const candidate = path.join(f.uri.fsPath, 'build', exeName);
        if (fs.existsSync(candidate)) return candidate;
    }

    // 2. Walk up from the file's directory looking for build/algo(.exe)
    let dir = path.dirname(filePath);
    for (let i = 0; i < 6; i++) {
        const candidate = path.join(dir, 'build', exeName);
        if (fs.existsSync(candidate)) return candidate;
        const parent = path.dirname(dir);
        if (parent === dir) break;
        dir = parent;
    }

    // 3. Fallback to PATH
    return 'algo';
}

function buildTaskEnv() {
    if (process.platform !== 'win32') return undefined;
    const basePath = process.env.PATH || process.env.Path || '';
    const extra = ['C:\\msys64\\ucrt64\\bin', 'C:\\msys64\\usr\\bin'].filter(p => fs.existsSync(p));
    if (extra.length === 0) return undefined;
    return { PATH: extra.join(';') + (basePath ? ';' + basePath : '') };
}

async function runAlgoTask(subcmd, extraArgs, filePath, focusTerminal) {
    const exe = findAlgoExe(filePath);
    const args = [subcmd, filePath, ...extraArgs];
    const execOpts = { cwd: path.dirname(filePath) };
    const env = buildTaskEnv();
    if (env) execOpts.env = env;

    const scope = vscode.workspace.getWorkspaceFolder(vscode.Uri.file(filePath)) || vscode.TaskScope.Workspace;
    const task = new vscode.Task(
        { type: 'algo', task: subcmd },
        scope,
        `Algo: ${subcmd} ${path.basename(filePath)}`,
        'Algo',
        new vscode.ShellExecution(exe, args, execOpts)
    );
    task.presentationOptions = {
        reveal: vscode.TaskRevealKind.Always,
        panel: vscode.TaskPanelKind.Shared,
        clear: true,
        focus: focusTerminal
    };
    await vscode.tasks.executeTask(task);
}

async function prepareEditor() {
    const editor = vscode.window.activeTextEditor;
    if (!editor) {
        vscode.window.showWarningMessage('No active Algo file.');
        return null;
    }
    if (editor.document.isDirty) {
        await editor.document.save();
    }
    return editor.document.uri.fsPath;
}

function activate(context) {
    const statusItem = vscode.window.createStatusBarItem(vscode.StatusBarAlignment.Right, 100);
    statusItem.text = '$(play) Algo Run';
    statusItem.tooltip = 'Run active .algo file (Ctrl+Shift+R)';
    statusItem.command = 'algolang.run';
    context.subscriptions.push(statusItem);

    const updateStatus = editor => {
        if (editor && editor.document.languageId === 'algo') statusItem.show();
        else statusItem.hide();
    };
    updateStatus(vscode.window.activeTextEditor);
    context.subscriptions.push(vscode.window.onDidChangeActiveTextEditor(updateStatus));

    context.subscriptions.push(
        vscode.commands.registerCommand('algolang.run', async () => {
            const filePath = await prepareEditor();
            if (filePath) await runAlgoTask('run', [], filePath, true);
        })
    );

    context.subscriptions.push(
        vscode.commands.registerCommand('algolang.build', async () => {
            const filePath = await prepareEditor();
            if (filePath) await runAlgoTask('build', [], filePath, false);
        })
    );

    context.subscriptions.push(
        vscode.commands.registerCommand('algolang.emitLLVM', async () => {
            const filePath = await prepareEditor();
            if (filePath) await runAlgoTask('ir', [], filePath, false);
        })
    );

    context.subscriptions.push(
        vscode.languages.registerCodeLensProvider('algo', {
            provideCodeLenses(doc) {
                const match = /^\s*(?:algorithme|d[eé]but)\b/im.exec(doc.getText());
                if (!match) return [];
                const line = doc.positionAt(match.index).line;
                const range = new vscode.Range(line, 0, line, match[0].length);
                return [
                    new vscode.CodeLens(range, { title: '\u25B6 Run', command: 'algolang.run' }),
                    new vscode.CodeLens(range, { title: '\u2699 Build', command: 'algolang.build' })
                ];
            }
        })
    );
}

function deactivate() {}

module.exports = { activate, deactivate };
