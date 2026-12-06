<script setup lang="ts">
import { onBeforeUnmount, onMounted, ref, watch } from "vue";
import { Terminal } from "@xterm/xterm";
import { FitAddon } from "@xterm/addon-fit";
import "@xterm/xterm/css/xterm.css";
import { invoke } from "@tauri-apps/api/core";
import { listen, type UnlistenFn } from "@tauri-apps/api/event";
import { AlertCircle, ChevronDown, ChevronRight, Trash2 } from "lucide-vue-next";
import { isTauriRuntime } from "../lsp/types";
import {
  formatDurationSeconds,
  parseRuntimeErrorLinks,
  useWorkspaceStore,
} from "../stores/workspace";

const workspace = useWorkspaceStore();
const termContainer = ref<HTMLDivElement | null>(null);
const showDetails = ref(false);

let terminal: Terminal | null = null;
let fitAddon: FitAddon | null = null;
let unlistenData: UnlistenFn | null = null;
let unlistenExit: UnlistenFn | null = null;
let resizeObserver: ResizeObserver | null = null;
let runBuffer = "";

function terminalTheme() {
  return workspace.theme === "dark"
    ? {
        background: "#0B1120",
        foreground: "#F8FAFC",
        cursor: "#F59E0B",
        selectionBackground: "#1E3A8A88",
        red: "#F87171",
        green: "#34D399",
        yellow: "#FBBF24",
        cyan: "#60A5FA",
      }
    : {
        background: "#FFFFFF",
        foreground: "#0F172A",
        cursor: "#1E3A8A",
        selectionBackground: "#BFDBFE",
        red: "#DC2626",
        green: "#059669",
        yellow: "#D97706",
        cyan: "#1E3A8A",
      };
}

function flushPendingWrites() {
  if (!terminal || workspace.consolePendingWrites.length === 0) return;
  const items = workspace.consolePendingWrites.splice(0);
  for (const chunk of items) {
    terminal.write(chunk);
  }
  terminal.scrollToBottom();
}

onMounted(async () => {
  if (!termContainer.value) return;

  terminal = new Terminal({
    fontFamily: "'JetBrains Mono', 'Cascadia Code', Consolas, monospace",
    fontSize: 13,
    scrollback: 5000,
    cursorBlink: false,
    convertEol: false,
    theme: terminalTheme(),
  });
  fitAddon = new FitAddon();
  terminal.loadAddon(fitAddon);
  terminal.open(termContainer.value);
  fitAddon.fit();

  terminal.onData((data) => {
    if (!isTauriRuntime() || !workspace.isRunning) return;
    void invoke("pty_write", { data });
  });

  resizeObserver = new ResizeObserver(() => {
    if (!fitAddon || !terminal) return;
    fitAddon.fit();
    if (isTauriRuntime() && workspace.isRunning) {
      void invoke("pty_resize", { rows: terminal.rows, cols: terminal.cols });
    }
  });
  resizeObserver.observe(termContainer.value);

  flushPendingWrites();

  if (isTauriRuntime()) {
    unlistenData = await listen<{ runId: number; data: string }>("pty://data", (event) => {
      const chunk = event.payload.data;
      runBuffer += chunk;
      workspace.consoleHasHistory = true;
      terminal?.write(chunk);
      terminal?.scrollToBottom();
    });

    unlistenExit = await listen<{ runId: number; code: number; durationMs: number }>(
      "pty://exit",
      (event) => {
        workspace.isRunning = false;
        if (terminal) {
          terminal.options.cursorBlink = false;
        }
        const { code, durationMs } = event.payload;
        const secs = formatDurationSeconds(durationMs);
        workspace.lastRunCode = code;
        workspace.lastRunStatus = `Programme terminé (code ${code}) en ${secs} s`;
        workspace.statusMessage = workspace.lastRunStatus;

        const targetUri = workspace.activeRunUri || workspace.activeTab?.uri || "";
        const parsedLinks = parseRuntimeErrorLinks(runBuffer, targetUri);
        workspace.runtimeErrorLinks = parsedLinks;
        runBuffer = "";

        const color = code === 0 ? "\x1b[32m" : "\x1b[31m";
        terminal?.write(`\r\n${color}${workspace.lastRunStatus}\x1b[0m\r\n`);
        terminal?.scrollToBottom();
      }
    );
  }
});

watch(
  () => workspace.isRunning,
  (running) => {
    if (!terminal) return;
    terminal.options.cursorBlink = running;
    if (running) {
      terminal.focus();
    } else {
      terminal.blur();
    }
  }
);

watch(
  () => workspace.consoleNonce,
  () => {
    runBuffer = "";
    showDetails.value = false;
    terminal?.clear();
  }
);

watch(
  () => workspace.consolePendingWrites.length,
  () => {
    flushPendingWrites();
  }
);

watch(
  () => workspace.theme,
  () => {
    if (terminal) {
      terminal.options.theme = terminalTheme();
    }
  }
);

onBeforeUnmount(() => {
  resizeObserver?.disconnect();
  unlistenData?.();
  unlistenExit?.();
  terminal?.dispose();
});
</script>

<template>
  <div class="console-wrap">
    <div class="console-bar">
      <span
        v-if="workspace.lastRunStatus"
        :class="['status-pill', workspace.lastRunCode === 0 ? 'ok' : 'err']"
      >
        {{ workspace.lastRunStatus }}
      </span>
      <span v-else class="hint">
        Console interactive (saisissez vos valeurs pour <code>Lire</code> ici)
      </span>

      <div class="console-actions">
        <button
          v-if="workspace.lastBuildDetails"
          type="button"
          class="mini-btn"
          @click="showDetails = !showDetails"
        >
          <ChevronDown v-if="showDetails" :size="13" />
          <ChevronRight v-else :size="13" />
          Détails
        </button>
        <button
          type="button"
          class="mini-btn"
          title="Effacer la console"
          @click="workspace.clearConsoleOutput()"
        >
          <Trash2 :size="13" />
          Effacer
        </button>
      </div>
    </div>

    <div v-if="workspace.runtimeErrorLinks.length > 0" class="rt-links">
      <button
        v-for="(link, i) in workspace.runtimeErrorLinks"
        :key="i"
        type="button"
        class="rt-link"
        @click="workspace.jumpTo(link.uri, link.line - 1, link.column - 1)"
      >
        <AlertCircle :size="13" />
        <span>Aller à la ligne {{ link.line }} — {{ link.text }}</span>
      </button>
    </div>

    <pre v-if="showDetails && workspace.lastBuildDetails" class="details-box">{{ workspace.lastBuildDetails }}</pre>

    <div ref="termContainer" class="xterm-host" @click="terminal?.focus()" />
  </div>
</template>

<style scoped>
.console-wrap {
  flex: 1;
  min-height: 0;
  display: flex;
  flex-direction: column;
}

.console-bar {
  display: flex;
  align-items: center;
  justify-content: space-between;
  padding: 4px 10px;
  border-bottom: 1px solid var(--border);
  background: var(--bg-panel);
  font-size: 12px;
}

.hint {
  color: var(--ink-muted);
}

.status-pill {
  padding: 2px 8px;
  border-radius: 999px;
  font-size: 11.5px;
  font-weight: 600;
}

.status-pill.ok {
  background: rgba(16, 185, 129, 0.15);
  color: var(--success);
}

.status-pill.err {
  background: var(--danger-soft);
  color: var(--danger);
}

.console-actions {
  display: flex;
  align-items: center;
  gap: 6px;
}

.mini-btn {
  display: inline-flex;
  align-items: center;
  gap: 4px;
  height: 22px;
  padding: 0 8px;
  border-radius: 5px;
  border: 1px solid var(--border);
  background: var(--bg-elev);
  color: var(--ink);
  font-size: 11.5px;
}

.mini-btn:hover {
  background: var(--bg-hover);
}

.rt-links {
  display: flex;
  flex-direction: column;
  gap: 2px;
  padding: 4px 10px;
  background: var(--danger-soft);
  border-bottom: 1px solid var(--border);
}

.rt-link {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  border: none;
  background: transparent;
  color: var(--danger);
  font-size: 12px;
  text-align: left;
  padding: 2px 0;
}

.rt-link:hover {
  text-decoration: underline;
}

.details-box {
  margin: 0;
  padding: 8px 12px;
  max-height: 90px;
  overflow: auto;
  font-family: var(--font-mono);
  font-size: 11.5px;
  background: var(--bg-elev);
  color: var(--ink-muted);
  border-bottom: 1px solid var(--border);
}

.xterm-host {
  flex: 1;
  min-height: 0;
  padding: 4px 8px;
  overflow: hidden;
}
</style>
