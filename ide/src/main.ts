import { createApp } from "vue";
import { createPinia } from "pinia";
import App from "./App.vue";
import { useWorkspaceStore } from "./stores/workspace";
import "./styles/theme.css";

const app = createApp(App);
const pinia = createPinia();
app.use(pinia);
useWorkspaceStore(pinia).initSystemThemeSync();
app.mount("#app");
