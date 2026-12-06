<script setup lang="ts">
import { Code2, Variable, Box, Braces } from "lucide-vue-next";
import { useWorkspaceStore } from "../stores/workspace";
import type { LspDocumentSymbol } from "../lsp/types";

const workspace = useWorkspaceStore();

function iconFor(kind: number) {
  if (kind === 12) return Code2; // Function / Procedure
  if (kind === 14) return Box; // Constant
  if (kind === 2) return Braces; // Algorithme root
  return Variable;
}

function jumpToSymbol(sym: LspDocumentSymbol) {
  const tab = workspace.activeTab;
  if (!tab) return;
  const pos = sym.selectionRange?.start ?? sym.range.start;
  workspace.jumpTo(tab.uri, pos.line, pos.character);
}
</script>

<template>
  <aside class="sidebar" aria-label="Plan du programme">
    <div class="sidebar-head">PLAN DU PROGRAMME</div>

    <div class="sidebar-body">
      <div v-if="workspace.activeSymbols.length === 0" class="empty">
        Aucun symbole détecté.
      </div>

      <template v-for="root in workspace.activeSymbols" :key="root.name">
        <button type="button" class="sym-row root" @click="jumpToSymbol(root)">
          <component :is="iconFor(root.kind)" :size="14" class="ic-root" />
          <span class="name">{{ root.name }}</span>
          <span class="detail">{{ root.detail }}</span>
        </button>

        <div v-for="child in root.children ?? []" :key="`${child.name}-${child.range.start.line}`">
          <button type="button" class="sym-row level-1" @click="jumpToSymbol(child)">
            <component :is="iconFor(child.kind)" :size="14" class="ic-child" />
            <span class="name">{{ child.name }}</span>
            <span v-if="child.detail" class="detail">{{ child.detail }}</span>
          </button>

          <button
            v-for="sub in child.children ?? []"
            :key="`${sub.name}-${sub.range.start.line}`"
            type="button"
            class="sym-row level-2"
            @click="jumpToSymbol(sub)"
          >
            <component :is="iconFor(sub.kind)" :size="13" class="ic-sub" />
            <span class="name">{{ sub.name }}</span>
            <span v-if="sub.detail" class="detail">{{ sub.detail }}</span>
          </button>
        </div>
      </template>
    </div>
  </aside>
</template>

<style scoped>
.sidebar {
  width: 240px;
  min-width: 200px;
  display: flex;
  flex-direction: column;
  background: var(--bg-panel);
  border-right: 1px solid var(--border);
  overflow: hidden;
}

.sidebar-head {
  height: 34px;
  display: flex;
  align-items: center;
  padding: 0 12px;
  font-size: 11px;
  font-weight: 700;
  letter-spacing: 0.06em;
  color: var(--ink-muted);
  border-bottom: 1px solid var(--border);
}

.sidebar-body {
  flex: 1;
  overflow-y: auto;
  padding: 6px 4px;
}

.empty {
  padding: 12px;
  color: var(--ink-muted);
  font-size: 12px;
}

.sym-row {
  width: 100%;
  display: flex;
  align-items: center;
  gap: 6px;
  padding: 5px 8px;
  border: none;
  border-radius: 5px;
  background: transparent;
  color: var(--ink);
  text-align: left;
  font-size: 12.5px;
}

.sym-row:hover {
  background: var(--bg-hover);
}

.sym-row.root {
  font-weight: 600;
}

.sym-row.level-1 {
  padding-left: 18px;
}

.sym-row.level-2 {
  padding-left: 32px;
  font-size: 12px;
}

.ic-root {
  color: var(--amber);
  flex-shrink: 0;
}

.ic-child {
  color: #60A5FA;
  flex-shrink: 0;
}

.ic-sub {
  color: var(--ink-muted);
  flex-shrink: 0;
}

.name {
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.detail {
  margin-left: auto;
  color: var(--ink-muted);
  font-family: var(--font-mono);
  font-size: 11px;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
  max-width: 95px;
}
</style>
