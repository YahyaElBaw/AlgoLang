<script setup lang="ts">
import { ref, watch } from "vue";
import { Download, Folder, RefreshCw, X } from "lucide-vue-next";
import { useWorkspaceStore } from "../stores/workspace";

const workspace = useWorkspaceStore();

const localDir = ref(workspace.settings.defaultProjectsDir);
const localTheme = ref(workspace.settings.theme);
const localFontSize = ref(workspace.settings.fontSize);
const localOptLevel = ref(workspace.settings.optLevel);
const localAutoArrows = ref(workspace.settings.autoReplaceArrows);
const localAutoSave = ref(workspace.settings.autoSave);

watch(
  () => workspace.settingsOpen,
  (open) => {
    if (!open) return;
    localDir.value = workspace.settings.defaultProjectsDir;
    localTheme.value = workspace.settings.theme;
    localFontSize.value = workspace.settings.fontSize;
    localOptLevel.value = workspace.settings.optLevel;
    localAutoArrows.value = workspace.settings.autoReplaceArrows;
    localAutoSave.value = workspace.settings.autoSave;
  }
);

async function browseFolder() {
  const chosen = await workspace.chooseProjectsDir();
  if (chosen) localDir.value = chosen;
}

async function applySettings() {
  await workspace.saveSettings({
    defaultProjectsDir: localDir.value.trim(),
    theme: localTheme.value,
    fontSize: Number(localFontSize.value) || 14,
    optLevel: localOptLevel.value,
    autoReplaceArrows: localAutoArrows.value,
    autoSave: localAutoSave.value,
    setupCompleted: true,
  });
  workspace.firstRunPrompt = false;
  workspace.settingsOpen = false;
}
</script>

<template>
  <div v-if="workspace.settingsOpen" class="modal-backdrop" role="dialog" aria-modal="true" aria-label="Paramètres">
    <div class="modal-card">
      <div class="modal-head">
        <h2>{{ workspace.firstRunPrompt ? "Bienvenue dans AlgoLang Studio" : "Paramètres" }}</h2>
        <button type="button" class="close-btn" title="Fermer" @click="workspace.settingsOpen = false">
          <X :size="16" />
        </button>
      </div>

      <p v-if="workspace.firstRunPrompt" class="welcome-note">
        Choisissez le dossier racine où vos nouveaux fichiers <code>.algo</code> seront enregistrés par défaut lors de l'exécution (<code>F5</code>).
      </p>

      <div class="form-grid">
        <label class="field">
          <span class="label">Dossier par défaut des fichiers <code>.algo</code></span>
          <div class="dir-row">
            <input v-model="localDir" type="text" class="input" placeholder="Ex. C:\Users\...\Documents\AlgoLang" />
            <button type="button" class="browse-btn" @click="browseFolder">
              <Folder :size="14" />
              Parcourir…
            </button>
          </div>
        </label>

        <div class="row-two">
          <label class="field">
            <span class="label">Thème</span>
            <select v-model="localTheme" class="input">
              <option value="system">Système (automatique)</option>
              <option value="light">Clair</option>
              <option value="dark">Sombre</option>
            </select>
          </label>

          <label class="field">
            <span class="label">Taille de police (px)</span>
            <input v-model.number="localFontSize" type="number" min="11" max="24" class="input" />
          </label>
        </div>

        <label class="field">
          <span class="label">Niveau d'optimisation par défaut</span>
          <select v-model="localOptLevel" class="input">
            <option value="O0">-O0 (rapide à compiler)</option>
            <option value="O1">-O1</option>
            <option value="O2">-O2 (recommandé)</option>
            <option value="O3">-O3 (maximal)</option>
          </select>
        </label>

        <label class="checkbox-row">
          <input v-model="localAutoArrows" type="checkbox" />
          <span>Remplacer automatiquement <code>&lt;-</code> par <code>←</code></span>
        </label>

        <label class="checkbox-row">
          <input v-model="localAutoSave" type="checkbox" />
          <span>Enregistrer automatiquement les fichiers déjà sauvegardés</span>
        </label>

        <div class="update-box">
          <div class="update-row">
            <span class="label">
              Version installée :
              <strong>{{ workspace.appVersion ? `v${workspace.appVersion}` : "—" }}</strong>
            </span>
            <div class="update-actions">
              <button
                type="button"
                class="browse-btn"
                :disabled="workspace.updateChecking || workspace.updateInstalling"
                @click="workspace.checkForUpdates(false)"
              >
                <RefreshCw :size="13" />
                <span>{{ workspace.updateChecking ? "Vérification…" : "Vérifier" }}</span>
              </button>
              <button
                v-if="workspace.updateInfo?.updateAvailable && !workspace.updateInfo.isMsix"
                type="button"
                class="btn-pri"
                :disabled="workspace.updateInstalling"
                @click="workspace.installUpdate()"
              >
                <Download :size="13" style="margin-right: 4px; vertical-align: -2px;" />
                <span>{{
                  workspace.updateInstalling
                    ? "Installation…"
                    : `Mettre à jour v${workspace.updateInfo.latestVersion}`
                }}</span>
              </button>
            </div>
          </div>
          <p v-if="workspace.updateStatus" class="update-note">{{ workspace.updateStatus }}</p>
        </div>
      </div>

      <div class="modal-foot">
        <button type="button" class="btn-sec" @click="workspace.settingsOpen = false">Annuler</button>
        <button type="button" class="btn-pri" @click="applySettings">Enregistrer les paramètres</button>
      </div>
    </div>
  </div>
</template>

<style scoped>
.modal-backdrop {
  position: fixed;
  inset: 0;
  background: rgba(15, 23, 42, 0.65);
  display: flex;
  align-items: center;
  justify-content: center;
  z-index: 50;
}

.modal-card {
  width: min(520px, 92vw);
  background: var(--bg-elev);
  border: 1px solid var(--border);
  border-radius: 12px;
  padding: 18px 20px;
  box-shadow: 0 20px 50px rgba(0, 0, 0, 0.45);
}

.modal-head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  margin-bottom: 12px;
}

.modal-head h2 {
  margin: 0;
  font-size: 16px;
}

.close-btn {
  border: none;
  background: transparent;
  color: var(--ink-muted);
  padding: 4px;
  border-radius: 6px;
}

.close-btn:hover {
  background: var(--bg-hover);
  color: var(--ink);
}

.welcome-note {
  margin: 0 0 12px;
  padding: 8px 10px;
  border-radius: 8px;
  background: var(--amber-soft);
  color: var(--ink);
  font-size: 12.5px;
}

.form-grid {
  display: flex;
  flex-direction: column;
  gap: 12px;
}

.row-two {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 10px;
}

.field {
  display: flex;
  flex-direction: column;
  gap: 5px;
}

.label {
  font-size: 12px;
  color: var(--ink-muted);
  font-weight: 600;
}

.dir-row {
  display: flex;
  gap: 6px;
}

.input {
  flex: 1;
  height: 32px;
  padding: 0 10px;
  border-radius: 6px;
  border: 1px solid var(--border);
  background: var(--bg);
  color: var(--ink);
  font-family: inherit;
  font-size: 12.5px;
}

.browse-btn {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  height: 32px;
  padding: 0 10px;
  border-radius: 6px;
  border: 1px solid var(--border);
  background: var(--bg-panel);
  color: var(--ink);
  font-size: 12.5px;
}

.browse-btn:hover {
  background: var(--bg-hover);
}

.checkbox-row {
  display: flex;
  align-items: center;
  gap: 8px;
  font-size: 12.5px;
  cursor: pointer;
}

.modal-foot {
  display: flex;
  justify-content: flex-end;
  gap: 8px;
  margin-top: 16px;
}

.btn-sec {
  height: 32px;
  padding: 0 12px;
  border-radius: 6px;
  border: 1px solid var(--border);
  background: transparent;
  color: var(--ink);
}

.btn-pri {
  height: 32px;
  padding: 0 14px;
  border-radius: 6px;
  border: none;
  background: var(--navy);
  color: #FFFFFF;
  font-weight: 600;
}

.btn-pri:hover {
  background: var(--navy-hover);
}

.update-box {
  margin-top: 4px;
  padding: 10px 12px;
  border-radius: 8px;
  border: 1px solid var(--border);
  background: var(--bg);
}

.update-row {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  flex-wrap: wrap;
}

.update-actions {
  display: flex;
  align-items: center;
  gap: 6px;
}

.update-note {
  margin: 6px 0 0;
  font-size: 12px;
  color: var(--ink-muted);
}
</style>
