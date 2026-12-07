import { createPinia, setActivePinia } from "pinia";
import { describe, expect, it } from "vitest";
import {
  algoMonarchTokens,
  extractAlgoName,
  WELCOME_ALGO_SOURCE,
} from "../monaco/algoLanguage";
import {
  formatDurationSeconds,
  parentDir,
  parseRuntimeErrorLinks,
  useWorkspaceStore,
} from "../stores/workspace";

describe("AlgoLang IDE frontend", () => {
  it("defines Monarch keywords matching brain.txt section 2", () => {
    const kws = algoMonarchTokens.keywords as string[];
    for (const kw of [
      "algorithme",
      "début",
      "fin",
      "pour",
      "faire",
      "finpour",
      "répéter",
      "retourner",
    ]) {
      expect(kws).toContain(kw);
    }
    const types = algoMonarchTokens.typeKeywords as string[];
    expect(types).toContain("entier");
    expect(types).toContain("chaîne");
  });

  it("extracts Algorithme name cleanly for Save-As defaults", () => {
    expect(extractAlgoName("Algorithme Premier\nDébut\nFin")).toBe("Premier");
    expect(extractAlgoName("// comment\n  algorithme Mon_Test2\nDébut\nFin")).toBe(
      "Mon_Test2"
    );
    expect(extractAlgoName("Var x : Entier")).toBe("SansNom");
  });

  it("extracts parent folder cleanly when saving files", () => {
    expect(parentDir("D:\\Roeya\\LongChaine.algo")).toBe("D:\\Roeya");
    expect(parentDir("D:\\Test.algo")).toBe("D:\\");
    expect(parentDir("/home/user/prog.algo")).toBe("/home/user");
    expect(parentDir("SansNom.algo")).toBe("");
  });

  it("parses runtime and compile error links cleanly (including ConPTY VT codes)", () => {
    const out =
      "erreur d'exécution (ligne 6) : indice 4 hors des bornes [1..3]\r\n" +
      "\x1b[H\x1b]0;D:\\Algo\\studio\\algoc.exe\x07\x1b[?25hd:\\Roeya\\psst.algo:2:12: erreur : « : » attendu\r\n";
    const links = parseRuntimeErrorLinks(out, "file:///d:/Roeya/psst.algo");
    expect(links).toHaveLength(2);
    expect(links[0].line).toBe(6);
    expect(links[1].line).toBe(2);
    expect(links[1].column).toBe(12);
    expect(links[1].text).toBe("d:\\Roeya\\psst.algo:2:12: erreur : « : » attendu");
    expect(formatDurationSeconds(240)).toBe("0,24");
  });

  it("initializes workspace with welcome tab and tracks diagnostics", () => {
    setActivePinia(createPinia());
    const store = useWorkspaceStore();
    expect(store.tabs).toHaveLength(1);
    expect(store.activeTab?.title).toBe("Bienvenue.algo");
    expect(store.activeTab?.content).toBe(WELCOME_ALGO_SOURCE);

    store.setDiagnostics("file:///Bienvenue.algo", [
      {
        range: { start: { line: 4, character: 4 }, end: { line: 4, character: 9 } },
        severity: 1,
        message: "variable « y » non déclarée",
      },
    ]);
    expect(store.activeDiagnostics).toHaveLength(1);
  });

  it("preserves console history across runs until clearConsoleOutput is called", () => {
    setActivePinia(createPinia());
    const store = useWorkspaceStore();
    store.pushConsoleOutput("Premier résultat\r\n");
    expect(store.consoleHasHistory).toBe(true);
    const nonceBefore = store.consoleNonce;

    store.prepareConsoleForNewRun();
    expect(store.consoleNonce).toBe(nonceBefore);
    expect(store.consolePendingWrites.length).toBeGreaterThanOrEqual(2);

    store.clearConsoleOutput();
    expect(store.consoleNonce).toBe(nonceBefore + 1);
    expect(store.consoleHasHistory).toBe(false);
    expect(store.consolePendingWrites).toHaveLength(0);
  });

  it("creates, updates, and closes tabs cleanly", () => {
    setActivePinia(createPinia());
    const store = useWorkspaceStore();
    store.newFile("Exo1.algo");
    expect(store.tabs).toHaveLength(2);
    expect(store.activeTab?.title).toBe("Exo1.algo");
    store.updateTabContent(store.activeTab!.id, "Algorithme Test\nDébut\nFin\n");
    expect(store.activeTab?.dirty).toBe(true);
    store.closeTab(store.activeTab!.id);
    expect(store.tabs).toHaveLength(1);
  });
});
