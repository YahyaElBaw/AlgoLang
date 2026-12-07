<script setup lang="ts">
import { onBeforeUnmount, onMounted, ref } from "vue";
import TopToolbar from "./components/TopToolbar.vue";
import SidebarOutline from "./components/SidebarOutline.vue";
import TabBar from "./components/TabBar.vue";
import MonacoEditor from "./components/MonacoEditor.vue";
import ProblemsPanel from "./components/ProblemsPanel.vue";
import ConsolePanel from "./components/ConsolePanel.vue";
import SettingsModal from "./components/SettingsModal.vue";
import StatusBar from "./components/StatusBar.vue";
import { AlgoLspClient } from "./lsp/client";
import { useWorkspaceStore } from "./stores/workspace";

const workspace = useWorkspaceStore();
const editorRef = ref<InstanceType<typeof MonacoEditor> | null>(null);

const lspClient = new AlgoLspClient(
  (uri, diags) => {
    workspace.setDiagnostics(uri, diags);
  },
  (status, detail) => {
    workspace.lspStatus = status;
    workspace.lspStatusDetail = detail ?? "";
  }
);

function handleKeydown(e: KeyboardEvent) {
  if (e.key === "F5") {
    e.preventDefault();
    if (e.shiftKey) {
      void workspace.stopProgram();
    } else if (!workspace.isRunning) {
      void workspace.runActiveProgram();
    }
    return;
  }

  if (!(e.ctrlKey || e.metaKey)) return;
  const k = e.key.toLowerCase();
  if (k === "n") {
    e.preventDefault();
    workspace.newFile();
  } else if (k === "o") {
    e.preventDefault();
    void workspace.openFile();
  } else if (k === "s") {
    e.preventDefault();
    void workspace.saveActiveFile(e.shiftKey);
  } else if (k === "b") {
    e.preventDefault();
    if (!workspace.isRunning) {
      void workspace.compileActiveProgram();
    }
  }
}

onMounted(async () => {
  document.documentElement.setAttribute("data-theme", workspace.theme);
  window.addEventListener("keydown", handleKeydown);
  await workspace.loadSettings();
  void lspClient.start();
  void workspace.checkForUpdates(true);
});

onBeforeUnmount(() => {
  window.removeEventListener("keydown", handleKeydown);
  void lspClient.stop();
});
</script>

<template>
  <div class="studio-shell">
    <TopToolbar @insert-symbol="(s) => editorRef?.insertText(s)" />

    <div class="workbench">
      <SidebarOutline />

      <main class="editor-column">
        <TabBar />
        <div class="editor-area">
          <MonacoEditor ref="editorRef" :lsp-client="lspClient" />
        </div>

        <div class="bottom-panel">
          <div class="bottom-tabs" role="tablist" aria-label="Panneaux inférieurs">
            <button
              type="button"
              role="tab"
              :aria-selected="workspace.bottomTab === 'console'"
              :class="['btab', { active: workspace.bottomTab === 'console' }]"
              @click="workspace.bottomTab = 'console'"
            >
              Console
            </button>
            <button
              type="button"
              role="tab"
              :aria-selected="workspace.bottomTab === 'problems'"
              :class="['btab', { active: workspace.bottomTab === 'problems' }]"
              @click="workspace.bottomTab = 'problems'"
            >
              Problèmes
              <span
                v-if="workspace.activeDiagnostics.length > 0"
                class="btab-badge"
              >
                {{ workspace.activeDiagnostics.length }}
              </span>
            </button>
          </div>

          <ConsolePanel v-show="workspace.bottomTab === 'console'" />
          <ProblemsPanel v-show="workspace.bottomTab === 'problems'" />
        </div>
      </main>
    </div>

    <StatusBar />
    <SettingsModal />
  </div>
</template>

<style scoped>
.studio-shell {
  display: flex;
  flex-direction: column;
  width: 100%;
  height: 100%;
}

.workbench {
  flex: 1;
  min-height: 0;
  display: flex;
}

.editor-column {
  flex: 1;
  min-width: 0;
  min-height: 0;
  display: flex;
  flex-direction: column;
}

.editor-area {
  flex: 1;
  min-height: 0;
}

.bottom-panel {
  height: 215px;
  display: flex;
  flex-direction: column;
  background: var(--bg-panel);
  border-top: 1px solid var(--border);
}

.bottom-tabs {
  height: 30px;
  display: flex;
  align-items: stretch;
  gap: 2px;
  padding: 0 8px;
  background: var(--bg-elev);
  border-bottom: 1px solid var(--border);
}

.btab {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  padding: 0 12px;
  border: none;
  border-bottom: 2px solid transparent;
  background: transparent;
  color: var(--ink-muted);
  font-size: 12px;
  font-weight: 600;
}

.btab.active {
  color: var(--ink);
  border-bottom-color: var(--amber);
}

.btab-badge {
  padding: 1px 6px;
  border-radius: 999px;
  background: var(--danger-soft);
  color: var(--danger);
  font-size: 11px;
}
</style>
