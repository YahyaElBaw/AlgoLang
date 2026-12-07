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
            "racinecarree", "RacineCarrée", "RacineCarrée(x : Réel) : Réel (prédéfinie)", "RacineCarrée($1)",
            "**`RacineCarrée(x : Réel) : Réel`** — Retourne la racine carrée de `x` (`x ≥ 0`).",
            "RacineCarrée(x : Réel) : Réel", "x : Réel",
        },
        {
            "sqrt", "sqrt", "sqrt(x : Réel) : Réel (prédéfinie)", "sqrt($1)",
            "**`sqrt(x : Réel) : Réel`** — Alias de `RacineCarrée(x)` : racine carrée de `x` (`x ≥ 0`).",
            "sqrt(x : Réel) : Réel", "x : Réel",
        },
        {
            "puiss", "puiss", "puiss(x, y : Réel) : Réel (prédéfinie)", "puiss($1, $2)",
            "**`puiss(x : Réel, y : Réel) : Réel`** — Retourne `x` élevé à la puissance `y` ($x^y$).",
            "puiss(x : Réel, y : Réel) : Réel", "x : Réel,y : Réel",
        },
        {
            "puissance", "Puissance", "Puissance(x, n : Réel) : Réel (prédéfinie)", "Puissance($1, $2)",
            "**`Puissance(x : Réel, n : Entier | Réel) : Réel`** — Retourne `x` élevé à la puissance `n` ($x^n$).",
            "Puissance(x : Réel, n : Entier | Réel) : Réel", "x : Réel,n : Entier | Réel",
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
            "tronc", "Tronc", "Tronc(x : Réel) : Entier (prédéfinie)", "Tronc($1)",
            "**`Tronc(x : Réel) : Entier`** — Supprime la partie décimale de `x` (`trunc(x)`).",
            "Tronc(x : Réel) : Entier", "x : Réel",
        },
        {
            "min", "Min", "Min(a, b, ...) ou Min(tableau) (prédéfinie)", "Min($1, $2)",
            "**`Min(...)`** — Plus petite valeur parmi 2+ nombres ou dans un tableau de nombres (ou ligne 1D d'une matrice).",
            "Min(x1, x2, ...) | Min(tableau)", "x1, x2, ... | tableau",
        },
        {
            "max", "Max", "Max(a, b, ...) ou Max(tableau) (prédéfinie)", "Max($1, $2)",
            "**`Max(...)`** — Plus grande valeur parmi 2+ nombres ou dans un tableau de nombres (ou ligne 1D d'une matrice).",
            "Max(x1, x2, ...) | Max(tableau)", "x1, x2, ... | tableau",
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
            "estchiffre", "EstChiffre", "EstChiffre(c : Caractère) : Booléen (prédéfinie)", "EstChiffre($1)",
            "**`EstChiffre(c : Caractère) : Booléen`** — Retourne `Vrai` si `c` est un chiffre `'0'..'9'`.",
            "EstChiffre(c : Caractère) : Booléen", "c : Caractère",
        },
        {
            "estlettre", "EstLettre", "EstLettre(c : Caractère) : Booléen (prédéfinie)", "EstLettre($1)",
            "**`EstLettre(c : Caractère) : Booléen`** — Retourne `Vrai` si `c` est une lettre `'a'..'z'` ou `'A'..'Z'`.",
            "EstLettre(c : Caractère) : Booléen", "c : Caractère",
        },
        {
            "majus", "majus", "majus(x : Caractère|Chaîne) : Caractère|Chaîne (prédéfinie)", "majus($1)",
            "**`majus(x : Caractère | Chaîne)`** — Convertit les lettres (accents français inclus pour `Chaîne`) en majuscules.",
            "majus(x : Caractère | Chaîne) : Caractère | Chaîne", "x : Caractère | Chaîne",
        },
        {
            "minus", "minus", "minus(x : Caractère|Chaîne) : Caractère|Chaîne (prédéfinie)", "minus($1)",
            "**`minus(x : Caractère | Chaîne)`** — Convertit les lettres (accents français inclus pour `Chaîne`) en minuscules.",
            "minus(x : Caractère | Chaîne) : Caractère | Chaîne", "x : Caractère | Chaîne",
        },
        {
            "long", "long", "long(x : Chaîne|Tableau) : Entier (prédéfinie)", "long($1)",
            "**`long(x : Chaîne | Tableau) : Entier`** — Retourne la longueur (nombre de caractères UTF-8 ou d'éléments).",
            "long(x : Chaîne | Tableau) : Entier", "x : Chaîne | Tableau",
        },
        {
            "concat", "concat", "concat(a, b : Chaîne) : Chaîne (prédéfinie)", "concat($1, $2)",
            "**`concat(a : Chaîne, b : Chaîne) : Chaîne`** — Concatène deux chaînes de caractères.",
            "concat(a : Chaîne, b : Chaîne) : Chaîne", "a : Chaîne,b : Chaîne",
        },
        {
            "pos", "pos", "pos(sous, ch : Chaîne) : Entier (prédéfinie)", "pos($1, $2)",
            "**`pos(sous : Chaîne, ch : Chaîne) : Entier`** — Indice (à partir de `0`) de `sous` dans `ch`, ou `-1` si absente.",
            "pos(sous : Chaîne, ch : Chaîne) : Entier", "sous : Chaîne,ch : Chaîne",
        },
        {
            "sous_chaine", "sous_chaine", "sous_chaine(ch : Chaîne, deb, nb : Entier) : Chaîne (prédéfinie)", "sous_chaine($1, $2, $3)",
            "**`sous_chaine(ch : Chaîne, deb : Entier, nb : Entier) : Chaîne`** — Extrait `nb` caractères UTF-8 à partir de la position `deb` (indexée à `0`).",
            "sous_chaine(ch : Chaîne, deb : Entier, nb : Entier) : Chaîne", "ch : Chaîne,deb : Entier,nb : Entier",
        },
        {
            "souschaine", "souschaine", "souschaine(ch : Chaîne, deb, nb : Entier) : Chaîne (prédéfinie)", "souschaine($1, $2, $3)",
            "**`souschaine(ch : Chaîne, deb : Entier, nb : Entier) : Chaîne`** — Extrait `nb` caractères UTF-8 à partir de la position `deb` (indexée à `0`).",
            "souschaine(ch : Chaîne, deb : Entier, nb : Entier) : Chaîne", "ch : Chaîne,deb : Entier,nb : Entier",
        },
        {
            "effacer", "Effacer", "Effacer(ch : Chaîne, p, nb : Entier) : Chaîne (prédéfinie)", "Effacer($1, $2, $3)",
            "**`Effacer(ch : Chaîne, p : Entier, nb : Entier) : Chaîne`** — Copie de `ch` sans les `nb` caractères à partir de la position `p` (`0..long(ch)-1`).",
            "Effacer(ch : Chaîne, p : Entier, nb : Entier) : Chaîne", "ch : Chaîne,p : Entier,nb : Entier",
        },
        {
            "inserer", "Insérer", "Insérer(ch, sous : Chaîne, p : Entier) : Chaîne (prédéfinie)", "Insérer($1, $2, $3)",
            "**`Insérer(ch : Chaîne, sous : Chaîne, p : Entier) : Chaîne`** — Copie de `ch` avec `sous` insérée à la position `p` (`0..long(ch)`).",
            "Insérer(ch : Chaîne, sous : Chaîne, p : Entier) : Chaîne", "ch : Chaîne,sous : Chaîne,p : Entier",
        },
        {
            "car", "Car", "Car(ch : Chaîne, i : Entier) : Caractère (prédéfinie)", "Car($1, $2)",
            "**`Car(ch : Chaîne, i : Entier) : Caractère`** — Retourne le caractère ASCII à la position `i` (`0..long(ch)-1`), équivalent en lecture à `ch[i]`.",
            "Car(ch : Chaîne, i : Entier) : Caractère", "ch : Chaîne,i : Entier",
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
