<script setup lang="ts">
import { X } from "lucide-vue-next";
import { useWorkspaceStore } from "../stores/workspace";

const workspace = useWorkspaceStore();
</script>

<template>
  <div class="tabbar" role="tablist" aria-label="Fichiers ouverts">
    <button
      v-for="tab in workspace.tabs"
      :key="tab.id"
      type="button"
      role="tab"
      :aria-selected="tab.id === workspace.activeTabId"
      :class="['tab', { active: tab.id === workspace.activeTabId }]"
      @click="workspace.activeTabId = tab.id"
    >
      <span class="tab-dot" v-if="tab.dirty" title="Modifications non enregistrées">●</span>
      <span class="tab-title">{{ tab.title }}</span>
      <span
        class="tab-close"
        role="button"
        tabindex="0"
        title="Fermer l'onglet"
        @click.stop="workspace.closeTab(tab.id)"
        @keydown.enter.stop="workspace.closeTab(tab.id)"
      >
        <X :size="13" />
      </span>
    </button>
  </div>
</template>

<style scoped>
.tabbar {
  height: 34px;
  display: flex;
  align-items: stretch;
  overflow-x: auto;
  background: var(--bg-panel);
  border-bottom: 1px solid var(--border);
}

.tab {
  display: inline-flex;
  align-items: center;
  gap: 7px;
  padding: 0 12px;
  border: none;
  border-right: 1px solid var(--border);
  border-top: 2px solid transparent;
  background: var(--tab-inactive);
  color: var(--ink-muted);
  font-size: 12.5px;
  white-space: nowrap;
}

.tab.active {
  background: var(--tab-active);
  color: var(--ink);
  border-top-color: var(--amber);
}

.tab-dot {
  color: var(--amber);
  font-size: 10px;
}

.tab-close {
  display: inline-flex;
  align-items: center;
  padding: 2px;
  border-radius: 4px;
  opacity: 0.7;
}

.tab-close:hover {
  opacity: 1;
  background: var(--bg-hover);
}
</style>
