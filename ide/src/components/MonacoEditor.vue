<script setup lang="ts">
import { onBeforeUnmount, onMounted, ref, watch } from "vue";
import * as monaco from "monaco-editor";
import EditorWorker from "monaco-editor/esm/vs/editor/editor.worker?worker";
import { ALGO_LANGUAGE_ID, registerAlgoLanguage } from "../monaco/algoLanguage";
import type { AlgoLspClient } from "../lsp/client";
import type { LspDiagnostic } from "../lsp/types";
import { useWorkspaceStore } from "../stores/workspace";

const props = defineProps<{
  lspClient: AlgoLspClient;
}>();

const containerRef = ref<HTMLDivElement | null>(null);
const workspace = useWorkspaceStore();

let editor: monaco.editor.IStandaloneCodeEditor | null = null;
const models = new Map<string, monaco.editor.ITextModel>();
let completionDisposable: monaco.IDisposable | null = null;
let symbolDisposable: monaco.IDisposable | null = null;
let hoverDisposable: monaco.IDisposable | null = null;
let definitionDisposable: monaco.IDisposable | null = null;
let signatureDisposable: monaco.IDisposable | null = null;
let suppressingChange = false;

function mapCompletionKind(lspKind?: number): monaco.languages.CompletionItemKind {
  switch (lspKind) {
    case 3:
      return monaco.languages.CompletionItemKind.Function;
    case 6:
      return monaco.languages.CompletionItemKind.Variable;
    case 7:
      return monaco.languages.CompletionItemKind.Class;
    case 14:
      return monaco.languages.CompletionItemKind.Keyword;
    case 15:
      return monaco.languages.CompletionItemKind.Snippet;
    case 21:
      return monaco.languages.CompletionItemKind.Constant;
    default:
      return monaco.languages.CompletionItemKind.Text;
  }
}

function mapSymbolKind(lspKind: number): monaco.languages.SymbolKind {
  switch (lspKind) {
    case 2:
      return monaco.languages.SymbolKind.Module;
    case 12:
      return monaco.languages.SymbolKind.Function;
    case 13:
      return monaco.languages.SymbolKind.Variable;
    case 14:
      return monaco.languages.SymbolKind.Constant;
    default:
      return monaco.languages.SymbolKind.Variable;
  }
}

function getOrCreateModel(uriStr: string, content: string): monaco.editor.ITextModel {
  const existing = models.get(uriStr);
  if (existing && !existing.isDisposed()) {
    return existing;
  }
  const uri = monaco.Uri.parse(uriStr);
  const model =
    monaco.editor.getModel(uri) ??
    monaco.editor.createModel(content, ALGO_LANGUAGE_ID, uri);
  models.set(uriStr, model);
  return model;
}

function applyDiagnostics(uriStr: string, diagnostics: LspDiagnostic[]) {
  const model = models.get(uriStr);
  if (!model || model.isDisposed()) return;
  const markers: monaco.editor.IMarkerData[] = diagnostics.map((d) => ({
    severity: monaco.MarkerSeverity.Error,
    source: d.source ?? "algo",
    message: d.message,
    startLineNumber: d.range.start.line + 1,
    startColumn: d.range.start.character + 1,
    endLineNumber: d.range.end.line + 1,
    endColumn: Math.max(d.range.end.character + 1, d.range.start.character + 2),
  }));
  monaco.editor.setModelMarkers(model, "algo-lsp", markers);
}

async function refreshActiveSymbols() {
  const tab = workspace.activeTab;
  if (!tab) return;
  try {
    const syms = await props.lspClient.documentSymbols(tab.uri);
    workspace.setSymbols(tab.uri, syms);
  } catch {
    // Ignore transient symbol errors while LSP initializes.
  }
}

function insertText(text: string) {
  if (!editor) return;
  const sel = editor.getSelection();
  if (!sel) return;
  editor.executeEdits("algo-symbol-bar", [
    { range: sel, text, forceMoveMarkers: true },
  ]);
  editor.focus();
}

defineExpose({ insertText });

onMounted(() => {
  if (!containerRef.value) return;

  (globalThis as unknown as { MonacoEnvironment?: { getWorker: () => Worker } }).MonacoEnvironment = {
    getWorker() {
      return new EditorWorker();
    },
  };

  registerAlgoLanguage(monaco);

  const active = workspace.activeTab;
  const initialModel = active
    ? getOrCreateModel(active.uri, active.content)
    : undefined;

  editor = monaco.editor.create(containerRef.value, {
    model: initialModel ?? null,
    theme: workspace.theme === "dark" ? "algo-dark" : "algo-light",
    automaticLayout: true,
    fontFamily: "'JetBrains Mono', 'Cascadia Code', Consolas, monospace",
    fontSize: workspace.settings.fontSize || 14,
    minimap: { enabled: false },
    scrollBeyondLastLine: false,
    renderLineHighlight: "all",
    tabSize: 4,
    insertSpaces: true,
  });

  editor.onDidChangeCursorPosition((e) => {
    workspace.cursorLine = e.position.lineNumber;
    workspace.cursorCol = e.position.column;
  });

  editor.onDidChangeModelContent((e) => {
    if (suppressingChange || !editor) return;
    const tab = workspace.activeTab;
    const model = editor.getModel();
    if (!tab || !model) return;

    if (
      workspace.settings.autoReplaceArrows &&
      e.changes.length === 1 &&
      e.changes[0].text === "-"
    ) {
      const pos = editor.getPosition();
      if (pos && pos.column >= 3) {
        const lineText = model.getLineContent(pos.lineNumber);
        if (lineText.slice(pos.column - 3, pos.column - 1) === "<-") {
          suppressingChange = true;
          editor.executeEdits("algo-auto-arrow", [
            {
              range: {
                startLineNumber: pos.lineNumber,
                startColumn: pos.column - 2,
                endLineNumber: pos.lineNumber,
                endColumn: pos.column,
              },
              text: "←",
              forceMoveMarkers: true,
            },
          ]);
          suppressingChange = false;
        }
      }
    }

    const text = model.getValue();
    workspace.updateTabContent(tab.id, text);
    props.lspClient.changeDocument(tab.uri, text);
    window.setTimeout(() => {
      void refreshActiveSymbols();
    }, 260);
  });

  completionDisposable = monaco.languages.registerCompletionItemProvider(
    ALGO_LANGUAGE_ID,
    {
      triggerCharacters: [" ", "("],
      async provideCompletionItems(model, position) {
        const items = await props.lspClient.completion(
          model.uri.toString(),
          position.lineNumber - 1,
          position.column - 1
        );
        const word = model.getWordUntilPosition(position);
        const range: monaco.IRange = {
          startLineNumber: position.lineNumber,
          endLineNumber: position.lineNumber,
          startColumn: word.startColumn,
          endColumn: word.endColumn,
        };
        return {
          suggestions: items.map((item) => ({
            label: item.label,
            kind: mapCompletionKind(item.kind),
            detail: item.detail,
            insertText: item.insertText ?? item.label,
            insertTextRules:
              item.insertTextFormat === 2
                ? monaco.languages.CompletionItemInsertTextRule.InsertAsSnippet
                : undefined,
            range,
          })),
        };
      },
    }
  );

  symbolDisposable = monaco.languages.registerDocumentSymbolProvider(
    ALGO_LANGUAGE_ID,
    {
      async provideDocumentSymbols(model) {
        const syms = await props.lspClient.documentSymbols(model.uri.toString());
        const mapSym = (
          s: NonNullable<typeof syms>[number]
        ): monaco.languages.DocumentSymbol => ({
          name: s.name,
          detail: s.detail ?? "",
          kind: mapSymbolKind(s.kind),
          tags: [],
          range: {
            startLineNumber: s.range.start.line + 1,
            startColumn: s.range.start.character + 1,
            endLineNumber: s.range.end.line + 1,
            endColumn: s.range.end.character + 1,
          },
          selectionRange: {
            startLineNumber: s.selectionRange.start.line + 1,
            startColumn: s.selectionRange.start.character + 1,
            endLineNumber: s.selectionRange.end.line + 1,
            endColumn: s.selectionRange.end.character + 1,
          },
          children: (s.children ?? []).map(mapSym),
        });
        return syms.map(mapSym);
      },
    }
  );

  hoverDisposable = monaco.languages.registerHoverProvider(ALGO_LANGUAGE_ID, {
    async provideHover(model, position) {
      const h = await props.lspClient.hover(
        model.uri.toString(),
        position.lineNumber - 1,
        position.column - 1
      );
      if (!h) return null;
      const val = typeof h.contents === "string" ? h.contents : h.contents.value;
      return {
        contents: [{ value: val }],
        range: h.range
          ? {
              startLineNumber: h.range.start.line + 1,
              startColumn: h.range.start.character + 1,
              endLineNumber: h.range.end.line + 1,
              endColumn: h.range.end.character + 1,
            }
          : undefined,
      };
    },
  });

  definitionDisposable = monaco.languages.registerDefinitionProvider(
    ALGO_LANGUAGE_ID,
    {
      async provideDefinition(model, position) {
        const loc = await props.lspClient.definition(
          model.uri.toString(),
          position.lineNumber - 1,
          position.column - 1
        );
        if (!loc) return null;
        return {
          uri: monaco.Uri.parse(loc.uri),
          range: {
            startLineNumber: loc.range.start.line + 1,
            startColumn: loc.range.start.character + 1,
            endLineNumber: loc.range.end.line + 1,
            endColumn: loc.range.end.character + 1,
          },
        };
      },
    }
  );

  signatureDisposable = monaco.languages.registerSignatureHelpProvider(
    ALGO_LANGUAGE_ID,
    {
      signatureHelpTriggerCharacters: ["(", ","],
      async provideSignatureHelp(model, position) {
        const help = await props.lspClient.signatureHelp(
          model.uri.toString(),
          position.lineNumber - 1,
          position.column - 1
        );
        if (!help || !help.signatures.length) return null;
        return {
          dispose() {},
          value: {
            signatures: help.signatures.map((s) => ({
              label: s.label,
              parameters: (s.parameters ?? []).map((p) => ({ label: p.label })),
            })),
            activeSignature: help.activeSignature ?? 0,
            activeParameter: help.activeParameter ?? 0,
          },
        };
      },
    }
  );

  if (active) {
    props.lspClient.openDocument(active.uri, active.content);
    void refreshActiveSymbols();
  }
});

watch(
  () => workspace.activeTabId,
  () => {
    if (!editor) return;
    const tab = workspace.activeTab;
    if (!tab) return;
    const model = getOrCreateModel(tab.uri, tab.content);
    suppressingChange = true;
    editor.setModel(model);
    suppressingChange = false;
    props.lspClient.openDocument(tab.uri, tab.content);
    applyDiagnostics(tab.uri, workspace.diagnosticsByUri[tab.uri] ?? []);
    void refreshActiveSymbols();
    editor.focus();
  }
);

watch(
  () => workspace.lspStatus,
  (status) => {
    if (status !== "connected") return;
    for (const tab of workspace.tabs) {
      props.lspClient.openDocument(tab.uri, tab.content);
    }
    void refreshActiveSymbols();
  }
);

watch(
  () => workspace.theme,
  (theme) => {
    monaco.editor.setTheme(theme === "dark" ? "algo-dark" : "algo-light");
  }
);

watch(
  () => workspace.settings.fontSize,
  (fontSize) => {
    editor?.updateOptions({ fontSize: fontSize || 14 });
  }
);

watch(
  () => workspace.diagnosticsByUri,
  (map) => {
    for (const [uri, diags] of Object.entries(map)) {
      applyDiagnostics(uri, diags);
    }
    void refreshActiveSymbols();
  },
  { deep: true }
);

watch(
  () => workspace.pendingJump,
  (jump) => {
    if (!jump || !editor) return;
    const tab = workspace.tabs.find((t) => t.uri === jump.uri);
    if (tab && tab.id !== workspace.activeTabId) {
      workspace.activeTabId = tab.id;
    }
    window.requestAnimationFrame(() => {
      if (!editor) return;
      editor.setPosition({ lineNumber: jump.line, column: jump.column });
      editor.revealLineInCenter(jump.line);
      editor.focus();
    });
  }
);

onBeforeUnmount(() => {
  completionDisposable?.dispose();
  symbolDisposable?.dispose();
  hoverDisposable?.dispose();
  definitionDisposable?.dispose();
  signatureDisposable?.dispose();
  editor?.dispose();
  for (const m of models.values()) {
    m.dispose();
  }
  models.clear();
});
</script>

<template>
  <div ref="containerRef" class="monaco-host" />
</template>

<style scoped>
.monaco-host {
  width: 100%;
  height: 100%;
  min-height: 0;
}
</style>
