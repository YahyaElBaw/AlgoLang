// Lexer.h - turns UTF-8 Algo source text into tokens.
#pragma once
#include "Diag.h"

#include <string>
#include <vector>

namespace algo {

enum class Tok {
    Eof, Ident, IntLit, RealLit, StrLit, CharLit,
    // Keywords (case- and accent-insensitive)
    KwAlgorithme, KwConst, KwVar, KwDebut, KwFin,
    KwEntier, KwReel, KwBooleen, KwCaractere, KwChaine, KwTableau, KwDe,
    KwSi, KwAlors, KwSinon, KwSinonSi, KwFinSi,
    KwTantQue, KwFaire, KwFinTantQue,
    KwPour, KwA, KwPas, KwFinPour,
    KwRepeter, KwJusqua,
    KwFonction, KwFinFonction, KwProcedure, KwFinProcedure, KwRetourner,
    KwLire, KwEcrire,
    KwEt, KwOu, KwNon, KwDiv, KwMod, KwVrai, KwFaux,
    // Symbols
    Assign, // ← <- :=
    Plus, Minus, Star, Slash,
    Eq, Ne, Lt, Le, Gt, Ge,
    LParen, RParen, LBracket, RBracket, Comma, Colon, Semicolon, DotDot,
};

struct Token {
    Tok kind;
    std::string text; // identifiers: normalized (lowercase, no accents)
    Loc loc;
    long long ival = 0;
    double rval = 0;
    Loc endLoc{};
};

std::vector<Token> lex(const std::string& src);
const char* tokName(Tok t);

} // namespace algo
