<script setup lang="ts">
import { computed } from "vue";
import { useWorkspaceStore } from "../stores/workspace";

const workspace = useWorkspaceStore();

const lspLabel = computed(() => {
  if (workspace.lspStatus === "connected") return "LSP connecté";
  if (workspace.lspStatus === "starting") return "LSP démarrage…";
  return workspace.lspStatusDetail || "LSP hors ligne";
});
</script>

<template>
  <footer class="statusbar" role="status">
    <span class="left">{{ workspace.statusMessage }}</span>
    <span class="right">
      <span>Ligne {{ workspace.cursorLine }}, Col {{ workspace.cursorCol }}</span>
      <span class="sep">|</span>
      <span>AlgoLang</span>
      <span class="sep">|</span>
      <span>v1.1.3</span>
      <span class="sep">|</span>
      <span class="lsp-status" :title="workspace.lspStatusDetail">
        <span :class="['dot', `dot-${workspace.lspStatus}`]" />
        {{ lspLabel }}
      </span>
    </span>
  </footer>
</template>

<style scoped>
.statusbar {
  height: 24px;
  display: flex;
  align-items: center;
  justify-content: space-between;
  padding: 0 12px;
  background: var(--navy);
  color: #FFFFFF;
  font-size: 11.5px;
  user-select: none;
}

.right {
  display: flex;
  align-items: center;
  gap: 8px;
}

.sep {
  opacity: 0.4;
}

.lsp-status {
  display: inline-flex;
  align-items: center;
  gap: 5px;
}

.dot {
  width: 8px;
  height: 8px;
  border-radius: 50%;
}

.dot-connected {
  background: var(--success);
}

.dot-starting {
  background: var(--amber);
}

.dot-error {
  background: var(--danger);
}
</style>
