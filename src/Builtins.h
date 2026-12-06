#pragma once
// Builtins.h - single metadata table for predefined AlgoLang functions used by LSP docs,
// completions, and signature help.

namespace algo {

struct BuiltinDocInfo {
    const char* normName;
    const char* displayName;
    const char* detail;
    const char* snippet;
    const char* hoverMd;
    const char* sigLabel;
    const char* sigParamsCsv; // comma-separated parameter labels
};

inline const BuiltinDocInfo* allBuiltinDocs(unsigned& count) {
    static const BuiltinDocInfo kBuiltins[] = {
        {
            "abs", "abs", "abs(x : Entier|Réel) : Entier|Réel (prédéfinie)", "abs($1)",
            "**`abs(x : Entier | Réel)`** — Retourne la valeur absolue de `x`.",
            "abs(x : Entier | Réel) : Entier | Réel", "x : Entier | Réel",
        },
        {
            "racine", "racine", "racine(x : Réel) : Réel (prédéfinie)", "racine($1)",
            "**`racine(x : Réel) : Réel`** — Retourne la racine carrée de `x` (`x ≥ 0`).",
            "racine(x : Réel) : Réel", "x : Réel",
        },
        {
            "sqrt", "sqrt", "sqrt(x : Réel) : Réel (prédéfinie)", "sqrt($1)",
            "**`sqrt(x : Réel) : Réel`** — Alias de `racine(x)` : racine carrée de `x` (`x ≥ 0`).",
            "sqrt(x : Réel) : Réel", "x : Réel",
        },
        {
            "puiss", "puiss", "puiss(x, y : Réel) : Réel (prédéfinie)", "puiss($1, $2)",
            "**`puiss(x : Réel, y : Réel) : Réel`** — Retourne `x` élevé à la puissance `y` ($x^y$).",
            "puiss(x : Réel, y : Réel) : Réel", "x : Réel,y : Réel",
        },
        {
            "pow", "pow", "pow(x, y : Réel) : Réel (prédéfinie)", "pow($1, $2)",
            "**`pow(x : Réel, y : Réel) : Réel`** — Alias de `puiss(x, y)` ($x^y$).",
            "pow(x : Réel, y : Réel) : Réel", "x : Réel,y : Réel",
        },
        {
            "carre", "carré", "carré(x : Entier|Réel) : Entier|Réel (prédéfinie)", "carré($1)",
            "**`carré(x : Entier | Réel)`** — Retourne le carré de `x` (`x * x`).",
            "carré(x : Entier | Réel) : Entier | Réel", "x : Entier | Réel",
        },
        {
            "arrondi", "arrondi", "arrondi(x : Réel) : Entier (prédéfinie)", "arrondi($1)",
            "**`arrondi(x : Réel) : Entier`** — Retourne l'entier le plus proche de `x`.",
            "arrondi(x : Réel) : Entier", "x : Réel",
        },
        {
            "ent", "ent", "ent(x : Réel) : Entier (prédéfinie)", "ent($1)",
            "**`ent(x : Réel) : Entier`** — Retourne la partie entière par défaut (`floor(x)`).",
            "ent(x : Réel) : Entier", "x : Réel",
        },
        {
            "tronque", "tronque", "tronque(x : Réel) : Entier (prédéfinie)", "tronque($1)",
            "**`tronque(x : Réel) : Entier`** — Supprime la partie décimale de `x` (`trunc(x)`).",
            "tronque(x : Réel) : Entier", "x : Réel",
        },
        {
            "alea", "aléa", "aléa(min, max : Entier) : Entier (prédéfinie)", "aléa($1, $2)",
            "**`aléa(min, max : Entier) : Entier`** (ou `aléa(max)`) — Entier aléatoire dans `[min..max]` (ou `[0..max]`).",
            "aléa(min : Entier, max : Entier) : Entier", "min : Entier,max : Entier",
        },
        {
            "sin", "sin", "sin(x : Réel) : Réel (prédéfinie)", "sin($1)",
            "**`sin(x : Réel) : Réel`** — Sinus de `x` (en radians).",
            "sin(x : Réel) : Réel", "x : Réel",
        },
        {
            "cos", "cos", "cos(x : Réel) : Réel (prédéfinie)", "cos($1)",
            "**`cos(x : Réel) : Réel`** — Cosinus de `x` (en radians).",
            "cos(x : Réel) : Réel", "x : Réel",
        },
        {
            "tan", "tan", "tan(x : Réel) : Réel (prédéfinie)", "tan($1)",
            "**`tan(x : Réel) : Réel`** — Tangente de `x` (en radians).",
            "tan(x : Réel) : Réel", "x : Réel",
        },
        {
            "exp", "exp", "exp(x : Réel) : Réel (prédéfinie)", "exp($1)",
            "**`exp(x : Réel) : Réel`** — Exponentielle $e^x$.",
            "exp(x : Réel) : Réel", "x : Réel",
        },
        {
            "ln", "ln", "ln(x : Réel) : Réel (prédéfinie)", "ln($1)",
            "**`ln(x : Réel) : Réel`** — Logarithme népérien $\\ln(x)$ (`x > 0`).",
            "ln(x : Réel) : Réel", "x : Réel",
        },
        {
            "ord", "ord", "ord(c : Caractère) : Entier (prédéfinie)", "ord($1)",
            "**`ord(c : Caractère) : Entier`** — Retourne le code ASCII du caractère `c`.",
            "ord(c : Caractère) : Entier", "c : Caractère",
        },
        {
            "chr", "chr", "chr(n : Entier) : Caractère (prédéfinie)", "chr($1)",
            "**`chr(n : Entier) : Caractère`** — Retourne le caractère ASCII correspondant au code `n` (`0..127`).",
            "chr(n : Entier) : Caractère", "n : Entier",
        },
        {
            "majus", "majus", "majus(x : Caractère|Chaîne) : Caractère|Chaîne (prédéfinie)", "majus($1)",
            "**`majus(x : Caractère | Chaîne)`** — Convertit les lettres ASCII en majuscules.",
            "majus(x : Caractère | Chaîne) : Caractère | Chaîne", "x : Caractère | Chaîne",
        },
        {
            "minus", "minus", "minus(x : Caractère|Chaîne) : Caractère|Chaîne (prédéfinie)", "minus($1)",
            "**`minus(x : Caractère | Chaîne)`** — Convertit les lettres ASCII en minuscules.",
            "minus(x : Caractère | Chaîne) : Caractère | Chaîne", "x : Caractère | Chaîne",
        },
        {
            "long", "long", "long(ch : Chaîne) : Entier (prédéfinie)", "long($1)",
            "**`long(ch : Chaîne) : Entier`** — Retourne le nombre de caractères UTF-8 de `ch`.",
            "long(ch : Chaîne) : Entier", "ch : Chaîne",
        },
        {
            "concat", "concat", "concat(a, b : Chaîne) : Chaîne (prédéfinie)", "concat($1, $2)",
            "**`concat(a : Chaîne, b : Chaîne) : Chaîne`** — Concatène deux chaînes de caractères.",
            "concat(a : Chaîne, b : Chaîne) : Chaîne", "a : Chaîne,b : Chaîne",
        },
        {
            "pos", "pos", "pos(sous, ch : Chaîne) : Entier (prédéfinie)", "pos($1, $2)",
            "**`pos(sous : Chaîne, ch : Chaîne) : Entier`** — Position (indexée à 1) de `sous` dans `ch`, ou `0` si absente.",
            "pos(sous : Chaîne, ch : Chaîne) : Entier", "sous : Chaîne,ch : Chaîne",
        },
        {
            "sous_chaine", "sous_chaine", "sous_chaine(ch : Chaîne, deb, nb : Entier) : Chaîne (prédéfinie)", "sous_chaine($1, $2, $3)",
            "**`sous_chaine(ch : Chaîne, deb : Entier, nb : Entier) : Chaîne`** — Extrait `nb` caractères UTF-8 à partir de la position `deb` (indexée à 1).",
            "sous_chaine(ch : Chaîne, deb : Entier, nb : Entier) : Chaîne", "ch : Chaîne,deb : Entier,nb : Entier",
        },
        {
            "souschaine", "souschaine", "souschaine(ch : Chaîne, deb, nb : Entier) : Chaîne (prédéfinie)", "souschaine($1, $2, $3)",
            "**`souschaine(ch : Chaîne, deb : Entier, nb : Entier) : Chaîne`** — Alias de `sous_chaine(ch, deb, nb)`.",
            "souschaine(ch : Chaîne, deb : Entier, nb : Entier) : Chaîne", "ch : Chaîne,deb : Entier,nb : Entier",
        },
        {
            "convch", "convch", "convch(x : Entier|Réel) : Chaîne (prédéfinie)", "convch($1)",
            "**`convch(x : Entier | Réel) : Chaîne`** — Convertit un nombre en chaîne de caractères.",
            "convch(x : Entier | Réel) : Chaîne", "x : Entier | Réel",
        },
        {
            "estnum", "estnum", "estnum(ch : Chaîne) : Booléen (prédéfinie)", "estnum($1)",
            "**`estnum(ch : Chaîne) : Booléen`** — Retourne `Vrai` si `ch` représente un nombre valide.",
            "estnum(ch : Chaîne) : Booléen", "ch : Chaîne",
        },
        {
            "valeur", "valeur", "valeur(ch : Chaîne) : Réel (prédéfinie)", "valeur($1)",
            "**`valeur(ch : Chaîne) : Réel`** — Convertit une chaîne numérique en `Réel` (erreur si invalide).",
            "valeur(ch : Chaîne) : Réel", "ch : Chaîne",
        },
    };
    count = static_cast<unsigned>(sizeof(kBuiltins) / sizeof(kBuiltins[0]));
    return kBuiltins;
}

inline const BuiltinDocInfo* findBuiltinDoc(const char* normName) {
    unsigned n = 0;
    const BuiltinDocInfo* list = allBuiltinDocs(n);
    for (unsigned i = 0; i < n; ++i) {
        const char* a = list[i].normName;
        const char* b = normName;
        bool eq = true;
        while (*a || *b) {
            if (*a != *b) { eq = false; break; }
            ++a; ++b;
        }
        if (eq) return &list[i];
    }
    return nullptr;
}

} // namespace algo
