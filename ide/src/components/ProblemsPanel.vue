<script setup lang="ts">
import { AlertCircle, CheckCircle2 } from "lucide-vue-next";
import { useWorkspaceStore } from "../stores/workspace";

const workspace = useWorkspaceStore();

function summaryText(count: number): string {
  if (count === 0) return "Aucune erreur";
  if (count === 1) return "1 erreur";
  return `${count} erreurs`;
}
</script>

<template>
  <section class="problems" aria-label="Problèmes">
    <div class="problems-head">
      <span class="problems-title">PROBLÈMES</span>
      <span :class="['pill', workspace.activeDiagnostics.length > 0 ? 'pill-err' : 'pill-ok']">
        <AlertCircle v-if="workspace.activeDiagnostics.length > 0" :size="13" />
        <CheckCircle2 v-else :size="13" />
        {{ summaryText(workspace.activeDiagnostics.length) }}
      </span>
    </div>

    <div class="problems-list">
      <div v-if="workspace.activeDiagnostics.length === 0" class="empty">
        Aucun problème détecté dans ce fichier.
      </div>
      <button
        v-for="(diag, idx) in workspace.activeDiagnostics"
        :key="idx"
        type="button"
        class="diag-row"
        @click="workspace.activeTab && workspace.jumpTo(workspace.activeTab.uri, diag.range.start.line, diag.range.start.character)"
      >
        <AlertCircle :size="14" class="diag-icon" />
        <span class="diag-msg">{{ diag.message }}</span>
        <span class="diag-loc">
          Ligne {{ diag.range.start.line + 1 }}, Col {{ diag.range.start.character + 1 }}
        </span>
      </button>
    </div>
  </section>
</template>

<style scoped>
.problems {
  flex: 1;
  min-height: 0;
  display: flex;
  flex-direction: column;
  background: var(--bg-panel);
}

.problems-head {
  height: 32px;
  display: flex;
  align-items: center;
  gap: 10px;
  padding: 0 12px;
  border-bottom: 1px solid var(--border);
}

.problems-title {
  font-size: 11px;
  font-weight: 700;
  letter-spacing: 0.06em;
  color: var(--ink-muted);
}

.pill {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  padding: 2px 8px;
  border-radius: 999px;
  font-size: 11.5px;
  font-weight: 600;
}

.pill-ok {
  background: rgba(16, 185, 129, 0.14);
  color: var(--success);
}

.pill-err {
  background: var(--danger-soft);
  color: var(--danger);
}

.problems-list {
  flex: 1;
  overflow-y: auto;
  padding: 4px;
}

.empty {
  padding: 10px 12px;
  color: var(--ink-muted);
  font-size: 12.5px;
}

.diag-row {
  width: 100%;
  display: flex;
  align-items: center;
  gap: 8px;
  padding: 5px 10px;
  border: none;
  border-radius: 5px;
  background: transparent;
  color: var(--ink);
  text-align: left;
  font-size: 12.5px;
}

.diag-row:hover {
  background: var(--bg-hover);
}

.diag-icon {
  color: var(--danger);
  flex-shrink: 0;
}

.diag-msg {
  flex: 1;
}

.diag-loc {
  color: var(--ink-muted);
  font-family: var(--font-mono);
  font-size: 11.5px;
}
</style>
