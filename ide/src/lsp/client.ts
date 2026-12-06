import { invoke } from "@tauri-apps/api/core";
import { listen, type UnlistenFn } from "@tauri-apps/api/event";
import {
  isTauriRuntime,
  type JsonRpcMessage,
  type LspCompletionItem,
  type LspDiagnostic,
  type LspDocumentSymbol,
  type LspHover,
  type LspLocation,
  type LspSignatureHelp,
} from "./types";

type DiagnosticsHandler = (uri: string, diagnostics: LspDiagnostic[]) => void;
type StatusHandler = (status: "starting" | "connected" | "error", detail?: string) => void;

export class AlgoLspClient {
  private nextId = 1;
  private docVersions = new Map<string, number>();
  private debounceTimers = new Map<string, number>();
  private pending = new Map<
    number,
    { resolve: (value: unknown) => void; reject: (err: Error) => void }
  >();
  private unlistenMsg: UnlistenFn | null = null;
  private unlistenStatus: UnlistenFn | null = null;
  private ready = false;
  private onDiagnostics: DiagnosticsHandler;
  private onStatus: StatusHandler;

  constructor(onDiagnostics: DiagnosticsHandler, onStatus: StatusHandler) {
    this.onDiagnostics = onDiagnostics;
    this.onStatus = onStatus;
  }

  async start(): Promise<void> {
    if (!isTauriRuntime()) {
      this.onStatus("error", "Mode navigateur (LSP disponible dans l'application bureau)");
      return;
    }

    this.onStatus("starting");

    try {
      this.unlistenMsg = await listen<JsonRpcMessage>("lsp://message", (event) => {
        this.handleMessage(event.payload);
      });

      this.unlistenStatus = await listen<{ status: string; detail?: string }>(
        "lsp://status",
        (event) => {
          const st = event.payload.status;
          if (st === "stopped" || st === "error") {
            this.ready = false;
            this.onStatus("error", event.payload.detail ?? "Serveur LSP arrêté");
          }
        }
      );

      await invoke("lsp_start");
      await this.request("initialize", {
        processId: null,
        rootUri: null,
        capabilities: {
          textDocument: {
            completion: {
              completionItem: { snippetSupport: true },
            },
            publishDiagnostics: {},
            documentSymbol: { hierarchicalDocumentSymbolSupport: true },
          },
        },
      });
      await this.notify("initialized", {});
      this.ready = true;
      this.onStatus("connected");
    } catch (err) {
      this.ready = false;
      this.onStatus("error", err instanceof Error ? err.message : String(err));
    }
  }

  async stop(): Promise<void> {
    for (const timer of this.debounceTimers.values()) {
      window.clearTimeout(timer);
    }
    this.debounceTimers.clear();
    if (this.unlistenMsg) {
      this.unlistenMsg();
      this.unlistenMsg = null;
    }
    if (this.unlistenStatus) {
      this.unlistenStatus();
      this.unlistenStatus = null;
    }
    if (isTauriRuntime()) {
      try {
        await invoke("lsp_stop");
      } catch {
        // Ignore errors while shutting down.
      }
    }
    this.ready = false;
  }

  openDocument(uri: string, text: string): void {
    const ver = 1;
    this.docVersions.set(uri, ver);
    if (!this.ready) return;
    void this.notify("textDocument/didOpen", {
      textDocument: {
        uri,
        languageId: "algo",
        version: ver,
        text,
      },
    });
  }

  changeDocument(uri: string, text: string): void {
    const prev = this.debounceTimers.get(uri);
    if (prev !== undefined) {
      window.clearTimeout(prev);
    }
    const timer = window.setTimeout(() => {
      this.debounceTimers.delete(uri);
      const nextVer = (this.docVersions.get(uri) ?? 1) + 1;
      this.docVersions.set(uri, nextVer);
      if (!this.ready) return;
      void this.notify("textDocument/didChange", {
        textDocument: { uri, version: nextVer },
        contentChanges: [{ text }],
      });
    }, 200);
    this.debounceTimers.set(uri, timer);
  }

  closeDocument(uri: string): void {
    const prev = this.debounceTimers.get(uri);
    if (prev !== undefined) {
      window.clearTimeout(prev);
      this.debounceTimers.delete(uri);
    }
    this.docVersions.delete(uri);
    if (!this.ready) return;
    void this.notify("textDocument/didClose", {
      textDocument: { uri },
    });
  }

  async completion(
    uri: string,
    line: number,
    character: number
  ): Promise<LspCompletionItem[]> {
    if (!this.ready) return [];
    const res = await this.request("textDocument/completion", {
      textDocument: { uri },
      position: { line, character },
    });
    return Array.isArray(res) ? (res as LspCompletionItem[]) : [];
  }

  async documentSymbols(uri: string): Promise<LspDocumentSymbol[]> {
    if (!this.ready) return [];
    const res = await this.request("textDocument/documentSymbol", {
      textDocument: { uri },
    });
    return Array.isArray(res) ? (res as LspDocumentSymbol[]) : [];
  }

  async hover(uri: string, line: number, character: number): Promise<LspHover | null> {
    if (!this.ready) return null;
    const res = await this.request("textDocument/hover", {
      textDocument: { uri },
      position: { line, character },
    });
    return res ? (res as LspHover) : null;
  }

  async definition(uri: string, line: number, character: number): Promise<LspLocation | null> {
    if (!this.ready) return null;
    const res = await this.request("textDocument/definition", {
      textDocument: { uri },
      position: { line, character },
    });
    return res ? (res as LspLocation) : null;
  }

  async signatureHelp(
    uri: string,
    line: number,
    character: number
  ): Promise<LspSignatureHelp | null> {
    if (!this.ready) return null;
    const res = await this.request("textDocument/signatureHelp", {
      textDocument: { uri },
      position: { line, character },
    });
    return res ? (res as LspSignatureHelp) : null;
  }

  private async request(method: string, params: unknown): Promise<unknown> {
    const id = this.nextId++;
    const payload: JsonRpcMessage = {
      jsonrpc: "2.0",
      id,
      method,
      params,
    };
    return new Promise((resolve, reject) => {
      this.pending.set(id, { resolve, reject });
      invoke("lsp_send", { message: payload }).catch((err) => {
        this.pending.delete(id);
        reject(err instanceof Error ? err : new Error(String(err)));
      });
    });
  }

  private async notify(method: string, params: unknown): Promise<void> {
    if (!isTauriRuntime()) return;
    const payload: JsonRpcMessage = {
      jsonrpc: "2.0",
      method,
      params,
    };
    await invoke("lsp_send", { message: payload });
  }

  private handleMessage(msg: JsonRpcMessage): void {
    if (msg.id !== undefined && msg.id !== null) {
      const id = Number(msg.id);
      const entry = this.pending.get(id);
      if (!entry) return;
      this.pending.delete(id);
      if (msg.error) {
        entry.reject(new Error(msg.error.message));
      } else {
        entry.resolve(msg.result);
      }
      return;
    }

    if (msg.method === "textDocument/publishDiagnostics" && msg.params) {
      const p = msg.params as { uri?: string; diagnostics?: LspDiagnostic[] };
      if (typeof p.uri === "string" && Array.isArray(p.diagnostics)) {
        this.onDiagnostics(p.uri, p.diagnostics);
      }
    }
  }
}
