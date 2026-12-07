<script setup lang="ts">
import {
  FilePlus,
  FolderOpen,
  Save,
  SaveAll,
  Play,
  Square,
  Hammer,
  Settings,
  Sun,
  Moon,
  Monitor,
  Download,
} from "lucide-vue-next";
import { useWorkspaceStore, type StudioSettings } from "../stores/workspace";

const emit = defineEmits<{
  insertSymbol: [sym: string];
}>();

const workspace = useWorkspaceStore();
const quickSymbols = ["←", "≠", "≤", "≥", "à", "é", "è"];

function onOptChange(e: Event) {
  const val = (e.target as HTMLSelectElement).value as StudioSettings["optLevel"];
  void workspace.saveSettings({ optLevel: val });
}
</script>

<template>
  <header class="toolbar" role="toolbar" aria-label="Barre d'outils">
    <div class="brand">
      <svg class="brand-logo" viewBox="0 0 64 64" aria-hidden="true">
        <rect x="4" y="4" width="56" height="56" rx="14" fill="#1E3A8A" />
        <path d="M16 47L26.5 18H31.5L42 47H36.8L34.4 39.8H23.6L21.2 47H16ZM25 35.6H33L29 23.4L25 35.6Z" fill="#FFFFFF" />
        <polygon points="29,12 33.5,20 24.5,20" fill="#F59E0B" />
        <path d="M40 26H44.6V43H51V47H40V26Z" fill="#FFFFFF" />
      </svg>
      <span class="brand-title"><strong>Algo</strong><span>Lang</span> <small>Studio</small></span>
    </div>

    <div class="actions">
      <button type="button" class="btn" title="Nouveau fichier (Ctrl+N)" @click="workspace.newFile()">
        <FilePlus :size="15" />
        <span>Nouveau</span>
      </button>
      <button type="button" class="btn" title="Ouvrir (Ctrl+O)" @click="workspace.openFile()">
        <FolderOpen :size="15" />
        <span>Ouvrir</span>
      </button>
      <button type="button" class="btn" title="Enregistrer (Ctrl+S)" @click="workspace.saveActiveFile(false)">
        <Save :size="15" />
        <span>Enregistrer</span>
      </button>
      <button type="button" class="btn" title="Enregistrer sous (Ctrl+Shift+S)" @click="workspace.saveActiveFile(true)">
        <SaveAll :size="15" />
      </button>
    </div>

    <div class="run-group">
      <button
        type="button"
        class="btn btn-run"
        :disabled="workspace.isRunning"
        title="Exécuter le programme (F5)"
        @click="workspace.runActiveProgram()"
      >
        <Play :size="14" />
        <span>Exécuter</span>
      </button>
      <button
        v-if="workspace.isRunning"
        type="button"
        class="btn btn-stop"
        title="Arrêter l'exécution (Shift+F5)"
        @click="workspace.stopProgram()"
      >
        <Square :size="14" />
        <span>Arrêter</span>
      </button>
      <button
        type="button"
        class="btn"
        :disabled="workspace.isRunning"
        title="Compiler vers un exécutable natif (Ctrl+B)"
        @click="workspace.compileActiveProgram()"
      >
        <Hammer :size="14" />
        <span>Compiler</span>
      </button>
      <select
        class="opt-select"
        :value="workspace.settings.optLevel"
        title="Niveau d'optimisation LLVM"
        @change="onOptChange"
      >
        <option value="O0">-O0</option>
        <option value="O1">-O1</option>
        <option value="O2">-O2</option>
        <option value="O3">-O3</option>
      </select>
    </div>

    <div class="symbol-bar" role="group" aria-label="Symboles algorithmiques">
      <button
        v-for="sym in quickSymbols"
        :key="sym"
        type="button"
        class="sym-btn"
        :title="`Insérer « ${sym} »`"
        @click="emit('insertSymbol', sym)"
      >
        {{ sym }}
      </button>
    </div>

    <div class="spacer" />

    <button
      v-if="workspace.updateInfo?.updateAvailable && !workspace.updateInfo.isMsix"
      type="button"
      class="btn btn-update"
      :disabled="workspace.updateInstalling"
      :title="`Télécharger et installer AlgoLang Studio v${workspace.updateInfo.latestVersion}`"
      @click="workspace.installUpdate()"
    >
      <Download :size="14" />
      <span>
        {{
          workspace.updateInstalling
            ? "Mise à jour…"
            : `Mettre à jour v${workspace.updateInfo.latestVersion}`
        }}
      </span>
    </button>

    <button
      type="button"
      class="btn"
      title="Paramètres et dossier des projets"
      @click="workspace.settingsOpen = true"
    >
      <Settings :size="15" />
      <span>Paramètres</span>
    </button>

    <button
      type="button"
      class="btn"
      :title="
        workspace.settings.theme === 'system'
          ? 'Thème : Système (auto) — cliquer pour passer en clair'
          : workspace.settings.theme === 'light'
            ? 'Thème : Clair — cliquer pour passer en sombre'
            : 'Thème : Sombre — cliquer pour suivre le système'
      "
      @click="workspace.toggleTheme()"
    >
      <Monitor v-if="workspace.settings.theme === 'system'" :size="15" />
      <Sun v-else-if="workspace.settings.theme === 'light'" :size="15" />
      <Moon v-else :size="15" />
    </button>
  </header>
</template>

<style scoped>
.toolbar {
  height: 44px;
  display: flex;
  align-items: center;
  gap: 8px;
  padding: 0 12px;
  background: var(--bg-elev);
  border-bottom: 1px solid var(--border);
  user-select: none;
  overflow-x: auto;
}

.brand {
  display: flex;
  align-items: center;
  gap: 8px;
  padding-right: 10px;
  border-right: 1px solid var(--border);
  flex-shrink: 0;
}

.brand-logo {
  width: 26px;
  height: 26px;
}

.brand-title {
  font-size: 14px;
  letter-spacing: -0.01em;
}

.brand-title small {
  color: var(--amber);
  font-weight: 600;
  margin-left: 2px;
}

.actions,
.run-group {
  display: flex;
  align-items: center;
  gap: 4px;
  flex-shrink: 0;
}

.run-group {
  padding-left: 8px;
  border-left: 1px solid var(--border);
}

.btn {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  height: 28px;
  padding: 0 9px;
  border-radius: 6px;
  border: 1px solid transparent;
  background: transparent;
  color: var(--ink);
  font-size: 12.5px;
  font-weight: 500;
  white-space: nowrap;
}

.btn:hover:not(:disabled) {
  background: var(--bg-hover);
  border-color: var(--border);
}

.btn:disabled {
  opacity: 0.5;
  cursor: not-allowed;
}

.btn-run {
  background: var(--navy);
  color: #FFFFFF;
  border-color: var(--navy);
  font-weight: 600;
}

.btn-run:hover:not(:disabled) {
  background: var(--navy-hover);
  border-color: var(--navy-hover);
}

.btn-stop {
  background: var(--danger-soft);
  color: var(--danger);
  border-color: var(--danger);
  font-weight: 600;
}

.btn-update {
  background: var(--amber-soft);
  color: var(--amber);
  border-color: var(--amber);
  font-weight: 600;
}

.btn-update:hover:not(:disabled) {
  background: var(--amber);
  color: #111827;
}

.opt-select {
  height: 26px;
  padding: 0 6px;
  border-radius: 5px;
  border: 1px solid var(--border);
  background: var(--bg-panel);
  color: var(--ink);
  font-family: var(--font-mono);
  font-size: 11.5px;
}

.symbol-bar {
  display: flex;
  align-items: center;
  gap: 3px;
  padding-left: 8px;
  border-left: 1px solid var(--border);
  flex-shrink: 0;
}

.sym-btn {
  min-width: 26px;
  height: 26px;
  padding: 0 6px;
  border-radius: 5px;
  border: 1px solid var(--border);
  background: var(--bg-panel);
  color: var(--amber);
  font-family: var(--font-mono);
  font-size: 13px;
  font-weight: 600;
}

.sym-btn:hover {
  background: var(--amber-soft);
  border-color: var(--amber);
}

.spacer {
  flex: 1;
}
</style>
