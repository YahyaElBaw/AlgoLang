import type * as Monaco from "monaco-editor";

export const ALGO_LANGUAGE_ID = "algo";

export const WELCOME_ALGO_SOURCE = `Algorithme Bienvenue
// Bienvenue dans AlgoLang Studio !
// Modifiez ce fichier pour voir les diagnostics et l'autocomplétion en direct.

Fonction factorielle(n : Entier) : Entier
Var r, i : Entier
Début
    r ← 1
    Pour i de 2 à n Faire
        r ← r * i
    FinPour
    Retourner r
FinFonction

Var n : Entier
Début
    n ← 5
    Ecrire("5! = ", factorielle(n))
Fin
`;

export const NEW_ALGO_TEMPLATE = `Algorithme SansNom
Var
    i : Entier
Début
    Ecrire("Bonjour !")
Fin
`;

// Extracts the program name after `Algorithme` (fallback "SansNom") for Save-As defaults.
export function extractAlgoName(source: string): string {
  const cleaned = source
    .replace(/\/\*[\s\S]*?\*\//g, " ")
    .replace(/\/\/.*$/gm, " ");
  const match = cleaned.match(/\balgorithme\s+([a-zA-Z_\u00C0-\u00FF][a-zA-Z0-9_\u00C0-\u00FF]*)/i);
  if (!match || !match[1]) return "SansNom";
  return match[1].replace(/[\\/:*?"<>|]/g, "_");
}

let registered = false;

export const algoMonarchTokens: Monaco.languages.IMonarchLanguage = {
  defaultToken: "",
  ignoreCase: true,
  unicode: true,

  keywords: [
    "algorithme",
    "const",
    "var",
    "début",
    "debut",
    "fin",
    "tableau",
    "de",
    "si",
    "alors",
    "sinonsi",
    "sinon",
    "finsi",
    "tantque",
    "faire",
    "fintantque",
    "pour",
    "a",
    "à",
    "pas",
    "finpour",
    "répéter",
    "repeter",
    "jusqu'à",
    "jusqu'a",
    "jusqu’à",
    "fonction",
    "finfonction",
    "procédure",
    "procedure",
    "finprocédure",
    "finprocedure",
    "retourner",
    "lire",
    "ecrire",
    "écrire",
    "et",
    "ou",
    "non",
    "div",
    "mod",
    "vrai",
    "faux",
  ],

  typeKeywords: [
    "entier",
    "réel",
    "reel",
    "booléen",
    "booleen",
    "caractère",
    "caractere",
    "chaîne",
    "chaine",
  ],

  builtins: [
    "long",
    "abs",
    "racine",
    "racinecarrée",
    "racinecarree",
    "sqrt",
    "puiss",
    "puissance",
    "pow",
    "carré",
    "carre",
    "arrondi",
    "ent",
    "tronque",
    "tronc",
    "min",
    "max",
    "aléa",
    "alea",
    "sin",
    "cos",
    "tan",
    "exp",
    "ln",
    "ord",
    "chr",
    "estchiffre",
    "estlettre",
    "majus",
    "minus",
    "concat",
    "pos",
    "sous_chaine",
    "souschaine",
    "effacer",
    "insérer",
    "inserer",
    "car",
    "convch",
    "estnum",
    "valeur",
  ],

  operators: [
    "←",
    "<-",
    ":=",
    "≠",
    "<>",
    "!=",
    "≤",
    "<=",
    "≥",
    ">=",
    "=",
    "<",
    ">",
    "+",
    "-",
    "*",
    "/",
  ],

  tokenizer: {
    root: [
      [/[ \t\r\n]+/, "white"],
      [/\/\/.*$/, "comment"],
      [/\/\*/, "comment", "@comment"],
      [/"([^"\\]|\\.)*$/, "string.invalid"],
      [/"/, "string", "@string"],
      [/'([^'\\]|\\.)'/, "string.char"],

      [/\.\./, "delimiter"],
      [/\d+\.\d+([eE][+-]?\d+)?/, "number.float"],
      [/\d+[eE][+-]?\d+/, "number.float"],
      [/\d+/, "number"],

      [/←|<-|:=|≠|<>|!=|≤|<=|≥|>=|[=<>+\-*/]/, "operator"],
      [/[()[\],:;]/, "delimiter"],

      [
        /jusqu['’][aà]/i,
        "keyword",
      ],
      [
        /[a-zA-Z_\u00C0-\u00FF][a-zA-Z0-9_\u00C0-\u00FF]*/,
        {
          cases: {
            "@typeKeywords": "type",
            "@builtins": "predefined",
            "@keywords": "keyword",
            "@default": "identifier",
          },
        },
      ],
    ],

    comment: [
      [/[^/*]+/, "comment"],
      [/\*\//, "comment", "@pop"],
      [/[/*]/, "comment"],
    ],

    string: [
      [/[^\\"]+/, "string"],
      [/\\./, "string.escape"],
      [/"/, "string", "@pop"],
    ],
  },
};

export function registerAlgoLanguage(monaco: typeof Monaco): void {
  if (registered) return;
  registered = true;

  monaco.languages.register({
    id: ALGO_LANGUAGE_ID,
    aliases: ["AlgoLang", "Algo", "algo"],
    extensions: [".algo"],
  });

  monaco.languages.setLanguageConfiguration(ALGO_LANGUAGE_ID, {
    comments: {
      lineComment: "//",
      blockComment: ["/*", "*/"],
    },
    brackets: [
      ["(", ")"],
      ["[", "]"],
    ],
    autoClosingPairs: [
      { open: "(", close: ")" },
      { open: "[", close: "]" },
      { open: '"', close: '"', notIn: ["string"] },
      { open: "'", close: "'", notIn: ["string"] },
    ],
    surroundingPairs: [
      { open: "(", close: ")" },
      { open: "[", close: "]" },
      { open: '"', close: '"' },
      { open: "'", close: "'" },
    ],
    folding: {
      markers: {
        start:
          /^\s*(algorithme|d[eé]but|si|pour|tant\s*que|tantque|r[eé]p[eé]ter|fonction|proc[eé]dure)\b/i,
        end: /^\s*(fin|fin\s*si|finsi|fin\s*pour|finpour|fin\s*tant\s*que|fintantque|jusqu['’]?[aà]|fin\s*fonction|finfonction|fin\s*proc[eé]dure|finprocedure)\b/i,
      },
    },
  });

  monaco.languages.setMonarchTokensProvider(ALGO_LANGUAGE_ID, algoMonarchTokens);

  monaco.editor.defineTheme("algo-dark", {
    base: "vs-dark",
    inherit: true,
    rules: [
      { token: "keyword", foreground: "93C5FD", fontStyle: "bold" },
      { token: "type", foreground: "34D399", fontStyle: "bold" },
      { token: "predefined", foreground: "F59E0B" },
      { token: "string", foreground: "FBBF24" },
      { token: "string.char", foreground: "FDE68A" },
      { token: "number", foreground: "FDE68A" },
      { token: "number.float", foreground: "FDE68A" },
      { token: "comment", foreground: "8899B2", fontStyle: "italic" },
      { token: "operator", foreground: "F59E0B" },
    ],
    colors: {
      "editor.background": "#1B212E",
      "editor.lineHighlightBackground": "#252E40",
      "editorLineNumber.foreground": "#6E7F99",
      "editorLineNumber.activeForeground": "#F59E0B",
      "editorCursor.foreground": "#F59E0B",
      "editor.selectionBackground": "#264F78AA",
    },
  });

  monaco.editor.defineTheme("algo-light", {
    base: "vs",
    inherit: true,
    rules: [
      { token: "keyword", foreground: "1E3A8A", fontStyle: "bold" },
      { token: "type", foreground: "047857", fontStyle: "bold" },
      { token: "predefined", foreground: "B45309" },
      { token: "string", foreground: "B45309" },
      { token: "string.char", foreground: "92400E" },
      { token: "number", foreground: "7C2D12" },
      { token: "number.float", foreground: "7C2D12" },
      { token: "comment", foreground: "64748B", fontStyle: "italic" },
      { token: "operator", foreground: "1E3A8A" },
    ],
    colors: {
      "editor.background": "#FFFFFF",
      "editor.lineHighlightBackground": "#F1F5F9",
      "editorLineNumber.foreground": "#94A3B8",
      "editorLineNumber.activeForeground": "#1E3A8A",
      "editorCursor.foreground": "#1E3A8A",
      "editor.selectionBackground": "#BFDBFE",
    },
  });
}
