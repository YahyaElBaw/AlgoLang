import { defineStore } from "pinia";
import { invoke } from "@tauri-apps/api/core";
import { open, save } from "@tauri-apps/plugin-dialog";
import { readTextFile, writeTextFile } from "@tauri-apps/plugin-fs";
import {
  isTauriRuntime,
  type LspDiagnostic,
  type LspDocumentSymbol,
} from "../lsp/types";
import {
  extractAlgoName,
  NEW_ALGO_TEMPLATE,
  WELCOME_ALGO_SOURCE,
} from "../monaco/algoLanguage";

export interface EditorTab {
  id: string;
  uri: string;
  title: string;
  path: string | null;
  content: string;
  dirty: boolean;
}

export interface PendingCursorJump {
  uri: string;
  line: number; // 1-based
  column: number; // 1-based
  nonce: number;
}

export type ThemeMode = "system" | "dark" | "light";

export interface StudioSettings {
  defaultProjectsDir: string;
  theme: ThemeMode;
  fontSize: number;
  autoSave: boolean;
  autoReplaceArrows: boolean;
  optLevel: "O0" | "O1" | "O2" | "O3";
  setupCompleted: boolean;
}

function resolveSystemTheme(): "dark" | "light" {
  if (typeof window !== "undefined" && window.matchMedia) {
    return window.matchMedia("(prefers-color-scheme: dark)").matches ? "dark" : "light";
  }
  return "dark";
}

function resolveEffectiveTheme(mode: string | undefined): "dark" | "light" {
  if (mode === "light") return "light";
  if (mode === "dark") return "dark";
  return resolveSystemTheme();
}

let systemThemeWatcherAttached = false;

export interface RuntimeErrorLink {
  uri: string;
  line: number; // 1-based
  column: number; // 1-based
  text: string;
}

export interface CompileOutput {
  ok: boolean;
  code: number;
  outputPath: string;
  diagnosticsText: string;
  rawDetails: string;
}

export interface UpdateInfo {
  currentVersion: string;
  latestVersion: string;
  updateAvailable: boolean;
  downloadUrl: string;
  sha256: string;
  isMsix: boolean;
}

function pathToUri(path: string): string {
  const norm = path.replace(/\\/g, "/");
  return norm.startsWith("/") ? `file://${norm}` : `file:///${norm}`;
}

function basename(path: string): string {
  const parts = path.split(/[/\\]/);
  return parts[parts.length - 1] || "SansNom.algo";
}

export function parentDir(path: string): string {
  const cleaned = path.replace(/[/\\]+$/, "");
  const sepIdx = Math.max(cleaned.lastIndexOf("\\"), cleaned.lastIndexOf("/"));
  if (sepIdx < 0) return "";
  if (sepIdx === 0) return "/";
  const dir = cleaned.slice(0, sepIdx);
  return /^[A-Za-z]:$/.test(dir) ? `${dir}\\` : dir;
}

function joinPath(dir: string, file: string): string {
  if (!dir) return file;
  const sep = dir.includes("\\") ? "\\" : "/";
  return dir.replace(/[/\\]+$/, "") + sep + file;
}

export function formatDurationSeconds(ms: number): string {
  return (ms / 1000).toFixed(2).replace(".", ",");
}

function stripTerminalSequences(raw: string): string {
  return raw
    .replace(/\x1b\][^\x07\x1b]*(?:\x07|\x1b\\)/g, "")
    .replace(/\x1b\[[0-9;?]*[ -/]*[@-~]/g, "")
    .replace(/\x1b[@-Z\\-_]/g, "")
    .replace(/[\x00-\x08\x0b-\x1f]/g, "")
    .trim();
}

export function parseRuntimeErrorLinks(
  text: string,
  fallbackUri: string
): RuntimeErrorLink[] {
  const links: RuntimeErrorLink[] = [];
  const seen = new Set<string>();
  for (const rawLine of text.split(/\r?\n/)) {
    const clean = stripTerminalSequences(rawLine);
    if (!clean) continue;

    // 1. Run-time error: `erreur d'exécution (ligne 6) : ...` or `(ligne 2)`
    const rtMatch = clean.match(/erreur d['’]ex[ée]cution.*?\(ligne\s+(\d+)\)/i);
    if (rtMatch) {
      const line = Number(rtMatch[1]);
      const key = `${fallbackUri}:${line}:1:${clean}`;
      if (!seen.has(key)) {
        seen.add(key);
        links.push({ uri: fallbackUri, line, column: 1, text: clean });
      }
      continue;
    }

    // 2. Compile error: `<file>:<line>:<col>: erreur : ...`
    const cmpMatch = clean.match(/((?:[A-Za-z]:)?[^\r\n:]+):(\d+):(\d+):\s*erreur\s*:\s*(.+)$/);
    if (cmpMatch) {
      const line = Number(cmpMatch[2]);
      const column = Number(cmpMatch[3]);
      const normalized = `${cmpMatch[1]}:${line}:${column}: erreur : ${cmpMatch[4]}`;
      const key = `${fallbackUri}:${line}:${column}:${normalized}`;
      if (!seen.has(key)) {
        seen.add(key);
        links.push({ uri: fallbackUri, line, column, text: normalized });
      }
    }
  }
  return links;
}

export const useWorkspaceStore = defineStore("workspace", {
  state: () => {
    const initialTab: EditorTab = {
      id: "tab-welcome",
      uri: "file:///Bienvenue.algo",
      title: "Bienvenue.algo",
      path: null,
      content: WELCOME_ALGO_SOURCE,
      dirty: false,
    };
    return {
      tabs: [initialTab] as EditorTab[],
      activeTabId: initialTab.id as string,
      untitledCounter: 1,
      cursorLine: 1,
      cursorCol: 1,
      theme: resolveEffectiveTheme("system") as "dark" | "light",
      lspStatus: "starting" as "starting" | "connected" | "error",
      lspStatusDetail: "",
      diagnosticsByUri: {} as Record<string, LspDiagnostic[]>,
      symbolsByUri: {} as Record<string, LspDocumentSymbol[]>,
      pendingJump: null as PendingCursorJump | null,
      statusMessage: "Prêt",
      bottomTab: "console" as "console" | "problems",
      isRunning: false,
      activeRunUri: "" as string,
      lastRunStatus: "",
      lastRunCode: null as number | null,
      lastBuildDetails: "",
      runtimeErrorLinks: [] as RuntimeErrorLink[],
      settingsOpen: false,
      firstRunPrompt: false,
      appVersion: "",
      updateInfo: null as UpdateInfo | null,
      updateChecking: false,
      updateInstalling: false,
      updateStatus: "",
      consoleNonce: 0,
      consoleHasHistory: false,
      consolePendingWrites: [] as string[],
      settings: {
        defaultProjectsDir: "",
        theme: "system",
        fontSize: 14,
        autoSave: false,
        autoReplaceArrows: true,
        optLevel: "O2",
        setupCompleted: true,
      } as StudioSettings,
    };
  },

  getters: {
    activeTab(state): EditorTab | undefined {
      return state.tabs.find((t) => t.id === state.activeTabId);
    },
    activeDiagnostics(state): LspDiagnostic[] {
      const tab = state.tabs.find((t) => t.id === state.activeTabId);
      return tab ? state.diagnosticsByUri[tab.uri] ?? [] : [];
    },
    activeSymbols(state): LspDocumentSymbol[] {
      const tab = state.tabs.find((t) => t.id === state.activeTabId);
      return tab ? state.symbolsByUri[tab.uri] ?? [] : [];
    },
  },

  actions: {
    initSystemThemeSync() {
      this.applyResolvedTheme();
      if (systemThemeWatcherAttached || typeof window === "undefined" || !window.matchMedia) {
        return;
      }
      systemThemeWatcherAttached = true;
      const mq = window.matchMedia("(prefers-color-scheme: dark)");
      const handler = () => {
        if (this.settings.theme === "system") {
          this.applyResolvedTheme();
        }
      };
      if (typeof mq.addEventListener === "function") {
        mq.addEventListener("change", handler);
      } else if (typeof mq.addListener === "function") {
        mq.addListener(handler);
      }
    },

    applyResolvedTheme() {
      this.theme = resolveEffectiveTheme(this.settings.theme);
      if (typeof document !== "undefined") {
        document.documentElement.setAttribute("data-theme", this.theme);
      }
    },

    async loadSettings() {
      this.initSystemThemeSync();
      if (!isTauriRuntime()) return;
      try {
        if (!this.appVersion) {
          this.appVersion = await invoke<string>("get_app_version");
        }
        const loaded = await invoke<StudioSettings>("get_studio_settings");
        const mode: ThemeMode =
          loaded.theme === "light" || loaded.theme === "dark" || loaded.theme === "system"
            ? loaded.theme
            : "system";
        this.settings = { ...loaded, theme: mode };
        this.applyResolvedTheme();
        if (!loaded.setupCompleted) {
          this.firstRunPrompt = true;
          this.settingsOpen = true;
        }
      } catch {
        // Keep defaults on error.
      }
    },

    async saveSettings(partial?: Partial<StudioSettings>) {
      if (partial) {
        this.settings = { ...this.settings, ...partial };
      }
      this.applyResolvedTheme();
      if (!isTauriRuntime()) return;
      try {
        this.settings = await invoke<StudioSettings>("save_studio_settings", {
          settings: this.settings,
        });
      } catch (err) {
        this.statusMessage =
          err instanceof Error ? err.message : "Erreur d'enregistrement des paramètres";
      }
    },

    async chooseProjectsDir(): Promise<string | null> {
      if (!isTauriRuntime()) return null;
      const selected = await open({
        directory: true,
        multiple: false,
        title: "Choisir le dossier racine de vos fichiers .algo",
        defaultPath: this.settings.defaultProjectsDir || undefined,
      });
      if (!selected || typeof selected !== "string") return null;
      await invoke("ensure_directory", { path: selected });
      await this.saveSettings({
        defaultProjectsDir: selected,
        setupCompleted: true,
      });
      return selected;
    },

    async toggleTheme() {
      const order: ThemeMode[] = ["system", "light", "dark"];
      const idx = order.indexOf(this.settings.theme);
      const next = order[(idx + 1) % order.length];
      await this.saveSettings({ theme: next });
    },

    newFile(title?: string, content?: string) {
      const num = this.untitledCounter++;
      const name = title ?? `Algorithme_${num}.algo`;
      const id = `tab-${Date.now()}-${num}`;
      const tab: EditorTab = {
        id,
        uri: `file:///untitled-${num}/${name}`,
        title: name,
        path: null,
        content: content ?? NEW_ALGO_TEMPLATE,
        dirty: false,
      };
      this.tabs.push(tab);
      this.activeTabId = id;
    },

    async openFile() {
      if (!isTauriRuntime()) {
        this.statusMessage = "Ouverture de fichier disponible dans l'application bureau";
        return;
      }
      const selected = await open({
        multiple: false,
        title: "Ouvrir un fichier AlgoLang",
        defaultPath: this.settings.defaultProjectsDir || undefined,
        filters: [{ name: "Fichiers AlgoLang", extensions: ["algo"] }],
      });
      if (!selected || typeof selected !== "string") return;

      const existing = this.tabs.find((t) => t.path === selected);
      if (existing) {
        this.activeTabId = existing.id;
        return;
      }

      const content = await readTextFile(selected);
      const id = `tab-${Date.now()}`;
      const tab: EditorTab = {
        id,
        uri: pathToUri(selected),
        title: basename(selected),
        path: selected,
        content,
        dirty: false,
      };
      this.tabs.push(tab);
      this.activeTabId = id;
      this.statusMessage = `Ouvert : ${tab.title}`;
    },

    async saveActiveFile(
      forceSaveAs = false,
      customTitle?: string
    ): Promise<boolean> {
      const tab = this.activeTab;
      if (!tab) return false;
      if (!isTauriRuntime()) {
        this.statusMessage = "Enregistrement disponible dans l'application bureau";
        return false;
      }

      let targetPath = forceSaveAs ? null : tab.path;
      if (!targetPath) {
        const algoName = extractAlgoName(tab.content);
        const suggestedName = `${algoName}.algo`;
        let rootDir = this.settings.defaultProjectsDir;
        if (rootDir) {
          try {
            await invoke("ensure_directory", { path: rootDir });
          } catch {
            // Let save dialog fall back gracefully if directory creation fails.
          }
        }
        const defaultPath = rootDir ? joinPath(rootDir, suggestedName) : suggestedName;

        const chosen = await save({
          title: customTitle ?? "Enregistrer le fichier AlgoLang",
          defaultPath,
          filters: [{ name: "Fichiers AlgoLang", extensions: ["algo"] }],
        });
        if (!chosen) return false;
        targetPath = chosen.toLowerCase().endsWith(".algo") ? chosen : `${chosen}.algo`;
      }

      await writeTextFile(targetPath, tab.content);
      tab.path = targetPath;
      tab.title = basename(targetPath);
      const nextUri = pathToUri(targetPath);
      if (tab.uri !== nextUri) {
        const oldDiags = this.diagnosticsByUri[tab.uri];
        delete this.diagnosticsByUri[tab.uri];
        if (oldDiags) this.diagnosticsByUri[nextUri] = oldDiags;
        tab.uri = nextUri;
      }
      tab.dirty = false;
      this.statusMessage = `Enregistré : ${tab.title}`;
      const savedDir = parentDir(targetPath);
      if (savedDir && savedDir !== this.settings.defaultProjectsDir) {
        await this.saveSettings({
          defaultProjectsDir: savedDir,
          setupCompleted: true,
        });
      }
      return true;
    },

    async ensureActiveSavedForRun(actionLabel = "l'exécution"): Promise<EditorTab | null> {
      const tab = this.activeTab;
      if (!tab) return null;
      if (!tab.path) {
        const saved = await this.saveActiveFile(
          true,
          `Enregistrer l'algorithme avant ${actionLabel}`
        );
        if (!saved) {
          this.statusMessage = "Action annulée (fichier non enregistré)";
          return null;
        }
      } else if (tab.dirty) {
        const saved = await this.saveActiveFile(false);
        if (!saved) return null;
      }
      return this.activeTab ?? null;
    },

    pushConsoleOutput(text: string) {
      this.consoleHasHistory = true;
      this.consolePendingWrites.push(text);
    },

    prepareConsoleForNewRun() {
      this.runtimeErrorLinks = [];
      this.lastRunStatus = "";
      this.lastRunCode = null;
      this.lastBuildDetails = "";
      if (this.consoleHasHistory) {
        this.pushConsoleOutput("\r\n\x1b[90m────────────────────────────────────────\x1b[0m\r\n");
      }
    },

    clearConsoleOutput() {
      this.consoleNonce += 1;
      this.consoleHasHistory = false;
      this.consolePendingWrites = [];
      this.runtimeErrorLinks = [];
      this.lastRunStatus = "";
      this.lastRunCode = null;
      this.lastBuildDetails = "";
    },

    async runActiveProgram() {
      if (!isTauriRuntime()) {
        this.statusMessage = "Exécution disponible dans l'application bureau";
        return;
      }
      const tab = await this.ensureActiveSavedForRun("l'exécution");
      if (!tab || !tab.path) return;

      this.bottomTab = "console";
      this.prepareConsoleForNewRun();
      this.activeRunUri = tab.uri;
      this.isRunning = true;
      this.statusMessage = `Exécution de ${tab.title}…`;
      this.pushConsoleOutput(`\x1b[36m▶ Exécution de ${tab.title} (-${this.settings.optLevel})\x1b[0m\r\n`);

      try {
        await invoke<number>("run_program", {
          filePath: tab.path,
          optLevel: this.settings.optLevel,
        });
      } catch (err) {
        this.isRunning = false;
        const msg = err instanceof Error ? err.message : String(err);
        this.pushConsoleOutput(`\x1b[31m${msg}\x1b[0m\r\n`);
        this.statusMessage = "Échec de l'exécution";
      }
    },

    async compileActiveProgram() {
      if (!isTauriRuntime()) {
        this.statusMessage = "Compilation disponible dans l'application bureau";
        return;
      }
      const tab = await this.ensureActiveSavedForRun("la compilation");
      if (!tab || !tab.path) return;

      this.bottomTab = "console";
      this.prepareConsoleForNewRun();
      this.activeRunUri = tab.uri;
      this.statusMessage = `Compilation de ${tab.title}…`;
      this.pushConsoleOutput(`\x1b[36m⚙ Compilation de ${tab.title} (-${this.settings.optLevel})…\x1b[0m\r\n`);

      try {
        const res = await invoke<CompileOutput>("compile_program", {
          filePath: tab.path,
          optLevel: this.settings.optLevel,
        });
        this.lastBuildDetails = res.rawDetails;
        this.lastRunCode = res.code;
        if (res.ok) {
          this.lastRunStatus = `Compilation réussie → ${basename(res.outputPath)}`;
          this.pushConsoleOutput(`\x1b[32m✓ ${this.lastRunStatus}\x1b[0m\r\n`);
          this.statusMessage = this.lastRunStatus;
        } else {
          this.lastRunStatus = `Échec de compilation (code ${res.code})`;
          if (res.diagnosticsText) {
            this.pushConsoleOutput(`\x1b[31m${res.diagnosticsText.replace(/\n/g, "\r\n")}\x1b[0m\r\n`);
            this.runtimeErrorLinks = parseRuntimeErrorLinks(res.diagnosticsText, tab.uri);
          } else {
            this.pushConsoleOutput(`\x1b[31m✗ Erreur de compilation (voir Détails)\x1b[0m\r\n`);
          }
          this.statusMessage = this.lastRunStatus;
        }
      } catch (err) {
        const msg = err instanceof Error ? err.message : String(err);
        this.pushConsoleOutput(`\x1b[31m${msg}\x1b[0m\r\n`);
        this.statusMessage = "Échec de compilation";
      }
    },

    async stopProgram() {
      if (!isTauriRuntime() || !this.isRunning) return;
      try {
        await invoke("stop_program");
        this.isRunning = false;
        this.pushConsoleOutput("\r\n\x1b[33m■ Programme arrêté par l'utilisateur.\x1b[0m\r\n");
        this.lastRunStatus = "Programme arrêté";
        this.statusMessage = "Programme arrêté";
      } catch {
        // Ignore stop errors.
      }
    },

    async checkForUpdates(silent = false) {
      if (!isTauriRuntime() || this.updateChecking) return;
      this.updateChecking = true;
      if (!silent) this.updateStatus = "Vérification en cours…";
      try {
        if (!this.appVersion) {
          this.appVersion = await invoke<string>("get_app_version");
        }
        const info = await invoke<UpdateInfo>("check_app_update");
        this.updateInfo = info;
        this.appVersion = info.currentVersion;
        if (info.updateAvailable) {
          this.updateStatus = info.isMsix
            ? `Nouvelle version v${info.latestVersion} disponible via Microsoft Store.`
            : `Mise à jour v${info.latestVersion} disponible.`;
        } else if (!silent) {
          this.updateStatus = `Vous utilisez déjà la dernière version (v${info.currentVersion}).`;
        }
      } catch (err) {
        if (!silent) {
          this.updateStatus = `Vérification impossible : ${String(err)}`;
        }
      } finally {
        this.updateChecking = false;
      }
    },

    async installUpdate() {
      if (!isTauriRuntime() || this.updateInstalling || !this.updateInfo?.updateAvailable) return;
      if (this.updateInfo.isMsix) {
        this.updateStatus =
          "Cette installation provient du Microsoft Store : ouvrez le Microsoft Store pour mettre à jour.";
        return;
      }
      this.updateInstalling = true;
      this.updateStatus = `Téléchargement de AlgoLang Studio v${this.updateInfo.latestVersion}…`;
      this.statusMessage = this.updateStatus;
      try {
        await invoke("install_app_update", {
          downloadUrl: this.updateInfo.downloadUrl,
          expectedSha256: this.updateInfo.sha256,
        });
      } catch (err) {
        this.updateStatus = `Échec de la mise à jour : ${String(err)}`;
        this.statusMessage = this.updateStatus;
        this.updateInstalling = false;
      }
    },

    closeTab(id: string) {
      const idx = this.tabs.findIndex((t) => t.id === id);
      if (idx === -1) return;
      const [removed] = this.tabs.splice(idx, 1);
      delete this.diagnosticsByUri[removed.uri];
      delete this.symbolsByUri[removed.uri];

      if (this.tabs.length === 0) {
        this.newFile("SansNom.algo", NEW_ALGO_TEMPLATE);
        return;
      }
      if (this.activeTabId === id) {
        const fallback = this.tabs[Math.min(idx, this.tabs.length - 1)];
        this.activeTabId = fallback.id;
      }
    },

    updateTabContent(id: string, content: string) {
      const tab = this.tabs.find((t) => t.id === id);
      if (!tab) return;
      tab.content = content;
      tab.dirty = true;
    },

    setDiagnostics(uri: string, diagnostics: LspDiagnostic[]) {
      this.diagnosticsByUri[uri] = diagnostics;
    },

    setSymbols(uri: string, symbols: LspDocumentSymbol[]) {
      this.symbolsByUri[uri] = symbols;
    },

    jumpTo(uri: string, line0Based: number, char0Based: number) {
      this.pendingJump = {
        uri,
        line: line0Based + 1,
        column: char0Based + 1,
        nonce: Date.now() + Math.random(),
      };
    },
  },
});
